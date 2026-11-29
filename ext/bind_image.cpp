// Bindings for decoding images.
//
// The ImageDecoder_* classes are deliberately not bound: dui registers one per format
// with its factory at startup and picks by file header, so binding them would only
// expose machinery the caller never chooses. What is bound is the entry point they
// serve -- GlobalManager::ImageDecoders() -- which takes bytes or a path and gives back
// a decoded bitmap.
//
// IBitmap itself travels as a shared_ptr in dui, and Rice has no caster for a
// shared_ptr unless it is registered as its own wrapper class -- which would hand Ruby
// a Std:: wrapper and force `.get` at every call. RubyBitmap below is the small adapter
// that keeps the shared_ptr alive inside an ordinary Rice value instead, so the Ruby
// surface is a plain Bitmap with width/height/pixels and no wrapper object in between.
//
// There is no save-to-file: dui only ever hands bitmaps to its own renderer. What it
// does have is LockPixelBits(), the pixels as width * height * 4 bytes, which is enough
// for Ruby's own image tooling to take over from there.
//
// The channel order is the platform's native one, not a fixed A-R-G-B: on macOS it was
// verified byte-for-byte against PIL as R-G-B-A. Skia's N32 layout differs by platform,
// so anything reading the bytes should check rather than assume.

#include "dui_ruby.h"

#include <dui/dui.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace dui_ruby
{

namespace
{

/** What a decoded image is handed to Ruby as.
 *
 * Holding the shared_ptr here rather than raw means the bitmap cannot be freed while
 * Ruby still has the wrapper, and no registry of live bitmaps has to be maintained.
 */
struct RubyBitmap
{
    std::shared_ptr<ui::IBitmap> bitmap;

    bool IsValid() const { return bitmap != nullptr; }
};

ui::ImageDecodeParam MakeDecodeParam(Rice::Object path, Rice::Object data, float scale)
{
    ui::ImageDecodeParam param;
    param.m_fImageSizeScale = scale;

    const bool has_path = !path.is_nil();
    const bool has_data = !data.is_nil();
    if (has_path == has_data)
    {
        throw Rice::Exception(rb_eArgError, "pass exactly one of 'path' or 'data'");
    }

    if (has_path)
    {
        param.m_imageFilePath = ui::FilePath(
            Rice::detail::From_Ruby<std::string>().convert(path.value()));
        return param;
    }

    // dui keeps the buffer rather than copying it, so the param has to own one: the
    // Ruby String may go away as soon as this function returns.
    if (!RB_TYPE_P(data.value(), T_STRING))
    {
        throw Rice::Exception(rb_eTypeError, "data must be a String of bytes");
    }
    const char* buffer = RSTRING_PTR(data.value());
    const long length = RSTRING_LEN(data.value());
    param.m_pFileData = std::make_shared<std::vector<std::uint8_t>>(
        reinterpret_cast<const std::uint8_t*>(buffer),
        reinterpret_cast<const std::uint8_t*>(buffer) + length);
    return param;
}

} // namespace

void BindImage(Rice::Module& m)
{
    {
        auto cls = Rice::define_class_under<RubyBitmap>(m, "IBitmap");
        cls.define_constructor(Rice::Constructor<RubyBitmap>());

        cls.define_method("width", [](RubyBitmap& self) -> uint32_t {
            if (!self.IsValid())
            {
                throw Rice::Exception(rb_eRuntimeError, "dui: the bitmap has no data");
            }
            return self.bitmap->GetWidth();
        });
        cls.define_method("height", [](RubyBitmap& self) -> uint32_t {
            if (!self.IsValid())
            {
                throw Rice::Exception(rb_eRuntimeError, "dui: the bitmap has no data");
            }
            return self.bitmap->GetHeight();
        });
        cls.define_method("size", [](RubyBitmap& self) -> Rice::Array {
            if (!self.IsValid())
            {
                throw Rice::Exception(rb_eRuntimeError, "dui: the bitmap has no data");
            }
            Rice::Array result;
            result.push(self.bitmap->GetWidth());
            result.push(self.bitmap->GetHeight());
            return result;
        });
        cls.define_method("pixels", [](RubyBitmap& self) -> Rice::Object {
            // Locked, copied, unlocked: the lock is not held past this call, so a
            // bitmap the renderer is also using is not left locked.
            if (!self.IsValid())
            {
                throw Rice::Exception(rb_eRuntimeError, "dui: the bitmap has no data");
            }
            void* bits = self.bitmap->LockPixelBits();
            if (bits == nullptr)
            {
                throw Rice::Exception(rb_eRuntimeError,
                                      "dui: the bitmap has no pixel data");
            }
            const std::size_t length = static_cast<std::size_t>(self.bitmap->GetWidth())
                                     * self.bitmap->GetHeight() * 4;
            VALUE result = rb_str_new(static_cast<const char*>(bits),
                                      static_cast<long>(length));
            self.bitmap->UnLockPixelBits();
            return Rice::Object(result);
        });
        cls.define_method("clone", [](RubyBitmap& self) -> RubyBitmap {
            if (!self.IsValid())
            {
                throw Rice::Exception(rb_eRuntimeError, "dui: the bitmap has no data");
            }
            // Clone says the caller releases the result, and the shared_ptr here does.
            RubyBitmap copy;
            copy.bitmap = std::shared_ptr<ui::IBitmap>(self.bitmap->Clone());
            return copy;
        });
        cls.define_method("inspect", [](RubyBitmap& self) -> std::string {
            if (!self.IsValid())
            {
                return "<dui.IBitmap empty>";
            }
            return "<dui.IBitmap " + std::to_string(self.bitmap->GetWidth()) + "x"
                 + std::to_string(self.bitmap->GetHeight()) + ">";
        });
    }

    m.define_singleton_function(
        "decode_image",
        [](Rice::Object path, Rice::Object data, float scale) -> RubyBitmap {
            ui::ImageDecodeParam param = MakeDecodeParam(path, data, scale);
            RubyBitmap result;
            result.bitmap = ui::GlobalManager::Instance().ImageDecoders().DecodeImageData(
                param);
            if (!result.bitmap)
            {
                // Either no decoder claimed the format or the data was malformed; dui
                // does not distinguish, so neither can this.
                throw Rice::Exception(
                    rb_eRuntimeError,
                    "dui: could not decode the image (unsupported format or bad data)");
            }
            return result;
        },
        Rice::Arg("path") = Rice::Object(Qnil), Rice::Arg("data") = Rice::Object(Qnil),
        Rice::Arg("scale") = 1.0f,
        "Decode an image into an IBitmap. Pass either path or data. dui picks the "
        "decoder by the file header, so the format follows from the content rather "
        "than from the name -- there is no format argument.");
}

} // namespace dui_ruby
