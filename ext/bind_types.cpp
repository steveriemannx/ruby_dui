// Bindings for dui's small value types and the enums its setters take.
//
// These are prerequisites for the per-class methods, not a convenience: a control API
// like SetMargin(const UiMargin&, bool) is reachable from Ruby only once UiMargin exists
// as a registered type Rice can convert to. The same goes for the alignment and state
// enums, which appear in a few hundred signatures.
//
// Every one of these is a plain value with public fields and no ownership, so they are
// bound by value -- copied in and out -- rather than borrowed, and none of them needs
// the liveness guard the controls use.

#include "dui_ruby.h"

#include "bind_event_type.h"

#include <dui/dui.h>

#include <cstdio>
#include <string>

namespace dui_ruby
{

namespace
{

/** A rect-like type: four int32 fields, a 4-argument constructor, and equality.
 *
 * UiRect, UiMargin and UiPadding are separate C++ types that happen to be shaped
 * identically, so they share this rather than repeating it three times.
 */
template <class T>
void BindQuadType(Rice::Data_Type<T>& cls, const char* type_name)
{
    const std::string name(type_name);

    cls.define_constructor(Rice::Constructor<T>());
    cls.define_constructor(Rice::Constructor<T, int32_t, int32_t, int32_t, int32_t>(),
                           Rice::Arg("left"), Rice::Arg("top"), Rice::Arg("right"),
                           Rice::Arg("bottom"));
    cls.define_attr("left", &T::left);
    cls.define_attr("top", &T::top);
    cls.define_attr("right", &T::right);
    cls.define_attr("bottom", &T::bottom);
    cls.define_method("to_s", [name](T& self) -> std::string {
        return "<dui." + name + "(" + std::to_string(self.left) + ", "
             + std::to_string(self.top) + ", " + std::to_string(self.right) + ", "
             + std::to_string(self.bottom) + ")>";
    });
    cls.define_method("inspect", [name](T& self) -> std::string {
        return "<dui." + name + "(" + std::to_string(self.left) + ", "
             + std::to_string(self.top) + ", " + std::to_string(self.right) + ", "
             + std::to_string(self.bottom) + ")>";
    });
    cls.define_method("==", [](T& a, T& b) -> bool {
        return a.left == b.left && a.top == b.top && a.right == b.right
            && a.bottom == b.bottom;
    });
}

/** A two-int32 value: cx/cy or x/y, with equality and a readable inspect. */
template <class T>
void BindPairType(Rice::Data_Type<T>& cls, const char* type_name, const char* first,
                  const char* second, int32_t T::*first_field, int32_t T::*second_field)
{
    const std::string name(type_name);

    cls.define_constructor(Rice::Constructor<T>());
    cls.define_attr(first, first_field);
    cls.define_attr(second, second_field);
    cls.define_method("to_s", [name, first_field, second_field](T& self) -> std::string {
        return "<dui." + name + "(" + std::to_string(self.*first_field) + ", "
             + std::to_string(self.*second_field) + ")>";
    });
    cls.define_method("inspect", [name, first_field, second_field](T& self) -> std::string {
        return "<dui." + name + "(" + std::to_string(self.*first_field) + ", "
             + std::to_string(self.*second_field) + ")>";
    });
    cls.define_method("==", [first_field, second_field](T& a, T& b) -> bool {
        return a.*first_field == b.*first_field && a.*second_field == b.*second_field;
    });
}

} // namespace

void BindTypes(Rice::Module& m)
{
    // ---- enums -----------------------------------------------------------
    //
    // Member names lose dui's `k` prefix, matching how the event names are handled:
    // HorAlignType::Left rather than HorAlignType::kAlignLeft.

    Rice::define_enum_under<ui::HorAlignType>("HorAlignType", m)
        .define_value("Left", ui::HorAlignType::kAlignLeft)
        .define_value("Center", ui::HorAlignType::kAlignCenter)
        .define_value("Right", ui::HorAlignType::kAlignRight);

    Rice::define_enum_under<ui::VerAlignType>("VerAlignType", m)
        .define_value("Top", ui::VerAlignType::kAlignTop)
        .define_value("Center", ui::VerAlignType::kAlignCenter)
        .define_value("Bottom", ui::VerAlignType::kAlignBottom);

    Rice::define_enum_under<ui::CursorType>("CursorType", m)
        .define_value("Arrow", ui::CursorType::kCursorArrow)
        .define_value("IBeam", ui::CursorType::kCursorIBeam)
        .define_value("Hand", ui::CursorType::kCursorHand)
        .define_value("Wait", ui::CursorType::kCursorWait)
        .define_value("Cross", ui::CursorType::kCursorCross)
        .define_value("SizeWE", ui::CursorType::kCursorSizeWE)
        .define_value("SizeNS", ui::CursorType::kCursorSizeNS)
        .define_value("SizeNWSE", ui::CursorType::kCursorSizeNWSE)
        .define_value("SizeNESW", ui::CursorType::kCursorSizeNESW)
        .define_value("SizeAll", ui::CursorType::kCursorSizeAll)
        .define_value("No", ui::CursorType::kCursorNo);

    Rice::define_enum_under<ui::ControlStateType>("ControlStateType", m)
        .define_value("Normal", ui::kControlStateNormal)
        .define_value("Hot", ui::kControlStateHot)
        .define_value("Pushed", ui::kControlStatePushed)
        .define_value("Disabled", ui::kControlStateDisabled);

    Rice::define_enum_under<ui::UiFixedInt::Type>("UiFixedIntType", m)
        .define_value("Int32", ui::UiFixedInt::Type::Int32)
        .define_value("Stretch", ui::UiFixedInt::Type::Stretch)
        .define_value("Auto", ui::UiFixedInt::Type::Auto);

    // ---- value types -----------------------------------------------------

    {
        auto cls = Rice::define_class_under<ui::UiRect>(m, "UiRect");
        BindQuadType(cls, "UiRect");
    }
    {
        auto cls = Rice::define_class_under<ui::UiMargin>(m, "UiMargin");
        BindQuadType(cls, "UiMargin");
    }
    {
        auto cls = Rice::define_class_under<ui::UiPadding>(m, "UiPadding");
        BindQuadType(cls, "UiPadding");
    }

    {
        auto cls = Rice::define_class_under<ui::UiSize>(m, "UiSize");
        BindPairType(cls, "UiSize", "cx", "cy", &ui::UiSize::cx, &ui::UiSize::cy);
        cls.define_constructor(Rice::Constructor<ui::UiSize, int32_t, int32_t>(),
                               Rice::Arg("cx"), Rice::Arg("cy"));
    }

    {
        auto cls = Rice::define_class_under<ui::UiPoint>(m, "UiPoint");
        BindPairType(cls, "UiPoint", "x", "y", &ui::UiPoint::x, &ui::UiPoint::y);
        cls.define_constructor(Rice::Constructor<ui::UiPoint, int32_t, int32_t>(),
                               Rice::Arg("x"), Rice::Arg("y"));
    }

    {
        auto cls = Rice::define_class_under<ui::UiFixedInt>(m, "UiFixedInt");
        cls.define_constructor(Rice::Constructor<ui::UiFixedInt>());
        cls.define_constructor(Rice::Constructor<ui::UiFixedInt, int32_t>(),
                               Rice::Arg("value"));
        cls.define_attr("type", &ui::UiFixedInt::type);
        cls.define_attr("value", &ui::UiFixedInt::value);
        cls.define_method("to_s", [](ui::UiFixedInt& self) -> std::string {
            return "<dui.UiFixedInt(type=" + std::to_string(static_cast<int>(self.type))
                 + ", value=" + std::to_string(self.value) + ")>";
        });
        cls.define_method("inspect", [](ui::UiFixedInt& self) -> std::string {
            return "<dui.UiFixedInt(type=" + std::to_string(static_cast<int>(self.type))
                 + ", value=" + std::to_string(self.value) + ")>";
        });
    }

    {
        // UiColor travels as a packed ARGB word. One integer constructor rather than
        // the four pydui binds: Ruby has one integer type, and four overloads that all
        // take an Integer would only make every call ambiguous. The component forms are
        // named constructors instead.
        auto cls = Rice::define_class_under<ui::UiColor>(m, "UiColor");
        cls.define_constructor(Rice::Constructor<ui::UiColor>());
        cls.define_constructor(Rice::Constructor<ui::UiColor, uint32_t>(),
                               Rice::Arg("argb"),
                               "From a packed 0xAARRGGBB word.");
        cls.define_singleton_function("from_rgb", [](uint8_t r, uint8_t g,
                                                     uint8_t b) -> ui::UiColor {
            return ui::UiColor(r, g, b);
        }, Rice::Arg("r"), Rice::Arg("g"), Rice::Arg("b"), "An opaque colour.");
        cls.define_singleton_function("from_rgba", [](uint8_t a, uint8_t r, uint8_t g,
                                                      uint8_t b) -> ui::UiColor {
            return ui::UiColor(a, r, g, b);
        }, Rice::Arg("a"), Rice::Arg("r"), Rice::Arg("g"), Rice::Arg("b"));
        cls.define_method("argb", [](ui::UiColor& self) -> uint32_t {
            return self.GetARGB();
        });
        cls.define_method("argb=", [](ui::UiColor& self, uint32_t value) {
            self.SetARGB(value);
        }, Rice::Arg("value"));
        cls.define_method("is_empty", [](ui::UiColor& self) -> bool {
            return self.IsEmpty();
        });
        cls.define_method("to_colorref", [](ui::UiColor& self) -> uint32_t {
            return self.ToCOLORREF();
        });
        cls.define_method("set_from_colorref", [](ui::UiColor& self, uint32_t rgb) {
            self.SetFromCOLORREF(rgb);
        }, Rice::Arg("rgb"));
        cls.define_method("==", [](ui::UiColor& a, ui::UiColor& b) -> bool {
            return a.Equals(b);
        });
        cls.define_method("to_s", [](ui::UiColor& self) -> std::string {
            char buffer[24];
            std::snprintf(buffer, sizeof(buffer), "<dui.UiColor #%08X>", self.GetARGB());
            return buffer;
        });
        cls.define_method("inspect", [](ui::UiColor& self) -> std::string {
            char buffer[24];
            std::snprintf(buffer, sizeof(buffer), "<dui.UiColor #%08X>", self.GetARGB());
            return buffer;
        });
    }

    {
        auto cls = Rice::define_class_under<ui::UiPointF>(m, "UiPointF");
        cls.define_constructor(Rice::Constructor<ui::UiPointF>());
        cls.define_constructor(Rice::Constructor<ui::UiPointF, float, float>(),
                               Rice::Arg("x"), Rice::Arg("y"));
        cls.define_attr("x", &ui::UiPointF::x);
        cls.define_attr("y", &ui::UiPointF::y);
        cls.define_method("to_s", [](ui::UiPointF& self) -> std::string {
            return "<dui.UiPointF(" + std::to_string(self.x) + ", "
                 + std::to_string(self.y) + ")>";
        });
    }

    {
        auto cls = Rice::define_class_under<ui::UiSize64>(m, "UiSize64");
        cls.define_constructor(Rice::Constructor<ui::UiSize64>());
        cls.define_constructor(Rice::Constructor<ui::UiSize64, int64_t, int64_t>(),
                               Rice::Arg("cx"), Rice::Arg("cy"));
        cls.define_attr("cx", &ui::UiSize64::cx);
        cls.define_attr("cy", &ui::UiSize64::cy);
    }

    // ---- more enums ------------------------------------------------------

    BindEventType(m);

    Rice::define_enum_under<ui::LayoutType>("LayoutType", m)
        .define_value("Float", ui::LayoutType::FloatLayout)
        .define_value("H", ui::LayoutType::HLayout)
        .define_value("V", ui::LayoutType::VLayout)
        .define_value("HTile", ui::LayoutType::HTileLayout)
        .define_value("VTile", ui::LayoutType::VTileLayout)
        .define_value("HFlow", ui::LayoutType::HFlowLayout)
        .define_value("VFlow", ui::LayoutType::VFlowLayout)
        .define_value("VirtualH", ui::LayoutType::VirtualHLayout)
        .define_value("VirtualV", ui::LayoutType::VirtualVLayout)
        .define_value("VirtualHTile", ui::LayoutType::VirtualHTileLayout)
        .define_value("VirtualVTile", ui::LayoutType::VirtualVTileLayout)
        .define_value("Grid", ui::LayoutType::GridLayout);

    Rice::define_enum_under<ui::DpiAwarenessMode>("DpiAwarenessMode", m)
        .define_value("FromManifest", ui::DpiAwarenessMode::kFromManifest)
        .define_value("Unaware", ui::DpiAwarenessMode::kDpiUnaware)
        .define_value("SystemAware", ui::DpiAwarenessMode::kSystemDpiAware)
        .define_value("PerMonitorAware", ui::DpiAwarenessMode::kPerMonitorDpiAware)
        .define_value("PerMonitorAwareV2", ui::DpiAwarenessMode::kPerMonitorDpiAware_V2);

    // Registered as NoAnimation rather than None: a Ruby constant may be named None,
    // but the convention pydui set -- and the one the rest of this API follows -- is to
    // name a "none" value after what it means.
    Rice::define_enum_under<ui::AnimationType>("AnimationType", m)
        .define_value("NoAnimation", ui::AnimationType::kAnimationNone)
        .define_value("Hot", ui::AnimationType::kAnimationHot)
        .define_value("Alpha", ui::AnimationType::kAnimationAlpha)
        .define_value("Height", ui::AnimationType::kAnimationHeight)
        .define_value("Width", ui::AnimationType::kAnimationWidth)
        .define_value("Size", ui::AnimationType::kAnimationSize)
        .define_value("InoutXFromLeft", ui::AnimationType::kAnimationInoutXFromLeft)
        .define_value("InoutXFromRight", ui::AnimationType::kAnimationInoutXFromRight)
        .define_value("InoutYFromTop", ui::AnimationType::kAnimationInoutYFromTop)
        .define_value("InoutYFromBottom", ui::AnimationType::kAnimationInoutYFromBottom);

    Rice::define_enum_under<ui::EasingFunctionType>("EasingFunctionType", m)
        .define_value("EaseLinear", ui::EaseLinear)
        .define_value("EaseInSine", ui::EaseInSine)
        .define_value("EaseOutSine", ui::EaseOutSine)
        .define_value("EaseInOutSine", ui::EaseInOutSine)
        .define_value("EaseInQuad", ui::EaseInQuad)
        .define_value("EaseOutQuad", ui::EaseOutQuad)
        .define_value("EaseInOutQuad", ui::EaseInOutQuad)
        .define_value("EaseInCubic", ui::EaseInCubic)
        .define_value("EaseOutCubic", ui::EaseOutCubic)
        .define_value("EaseInOutCubic", ui::EaseInOutCubic)
        .define_value("EaseInQuart", ui::EaseInQuart)
        .define_value("EaseOutQuart", ui::EaseOutQuart)
        .define_value("EaseInOutQuart", ui::EaseInOutQuart)
        .define_value("EaseInQuint", ui::EaseInQuint)
        .define_value("EaseOutQuint", ui::EaseOutQuint)
        .define_value("EaseInOutQuint", ui::EaseInOutQuint)
        .define_value("EaseInExpo", ui::EaseInExpo)
        .define_value("EaseOutExpo", ui::EaseOutExpo)
        .define_value("EaseInOutExpo", ui::EaseInOutExpo)
        .define_value("EaseInCirc", ui::EaseInCirc)
        .define_value("EaseOutCirc", ui::EaseOutCirc)
        .define_value("EaseInOutCirc", ui::EaseInOutCirc)
        .define_value("EaseInBack", ui::EaseInBack)
        .define_value("EaseOutBack", ui::EaseOutBack)
        .define_value("EaseInOutBack", ui::EaseInOutBack)
        .define_value("EaseInElastic", ui::EaseInElastic)
        .define_value("EaseOutElastic", ui::EaseOutElastic)
        .define_value("EaseInOutElastic", ui::EaseInOutElastic)
        .define_value("EaseInBounce", ui::EaseInBounce)
        .define_value("EaseOutBounce", ui::EaseOutBounce)
        .define_value("EaseInOutBounce", ui::EaseInOutBounce);

    // Shadow::ShadowType is a plain enum nested in a class, so the values live at
    // ui::Shadow::kShadowDrawBig. The sentinels and the kShadowDrawDefault alias are
    // left out: they name values already bound under their real names.
    Rice::define_enum_under<ui::Shadow::ShadowType>("ShadowType", m)
        .define_value("DrawBig", ui::Shadow::kShadowDrawBig)
        .define_value("DrawBigRound", ui::Shadow::kShadowDrawBigRound)
        .define_value("DrawSmall", ui::Shadow::kShadowDrawSmall)
        .define_value("DrawSmallRound", ui::Shadow::kShadowDrawSmallRound)
        .define_value("DrawMenu", ui::Shadow::kShadowDrawMenu)
        .define_value("DrawMenuRound", ui::Shadow::kShadowDrawMenuRound)
        .define_value("DrawNone", ui::Shadow::kShadowDrawNone)
        .define_value("DrawNoneRound", ui::Shadow::kShadowDrawNoneRound)
        .define_value("DrawCustom", ui::Shadow::kShadowDrawCustom)
        .define_value("SystemDefault", ui::Shadow::kShadowSystemDefault)
        .define_value("SystemDoNotRound", ui::Shadow::kShadowSystemDoNotRound)
        .define_value("SystemRound", ui::Shadow::kShadowSystemRound)
        .define_value("SystemSmallRound", ui::Shadow::kShadowSystemSmallRound);

    // ---- the enums the remaining control APIs take -----------------------
    //
    // Registering an enum is what makes a method that mentions it bindable at all: the
    // generator skips a signature it cannot convert, so Combo::SetComboType,
    // DateTime::SetEditFormat and ListCtrl::SetListCtrlType would be unreachable for
    // want of a block like these.

    Rice::define_enum_under<ui::ListCtrlType>("ListCtrlType", m)
        .define_value("Report", ui::ListCtrlType::Report)
        .define_value("Icon", ui::ListCtrlType::Icon)
        .define_value("List", ui::ListCtrlType::List);

    Rice::define_enum_under<ui::ListCtrlSubItemSortFlag>("ListCtrlSubItemSortFlag", m)
        .define_value("Default", ui::kDefault)
        .define_value("ByGroup", ui::kSortByGroup)
        .define_value("NoCase", ui::kSortNoCase)
        .define_value("ByText", ui::kSortByText)
        .define_value("ByUserDataN", ui::kSortByUserDataN)
        .define_value("ByUserDataS", ui::kSortByUserDataS);

    Rice::define_enum_under<ui::Combo::ComboType>("ComboType", m)
        .define_value("DropList", ui::Combo::kCombo_DropList)
        .define_value("DropDown", ui::Combo::kCombo_DropDown);

    Rice::define_enum_under<ui::DateTime::EditFormat>("DateTimeEditFormat", m)
        .define_value("DateCalendar", ui::DateTime::EditFormat::kDateCalendar)
        .define_value("DateUpDown", ui::DateTime::EditFormat::kDateUpDown)
        .define_value("DateTimeUpDown", ui::DateTime::EditFormat::kDateTimeUpDown)
        .define_value("DateMinuteUpDown", ui::DateTime::EditFormat::kDateMinuteUpDown)
        .define_value("TimeUpDown", ui::DateTime::EditFormat::kTimeUpDown)
        .define_value("MinuteUpDown", ui::DateTime::EditFormat::kMinuteUpDown);

    Rice::define_enum_under<ui::RenderBackendType>("RenderBackendType", m)
        .define_value("Raster", ui::RenderBackendType::kRaster_BackendType)
        .define_value("NativeGL", ui::RenderBackendType::kNativeGL_BackendType)
        .define_value("Metal", ui::RenderBackendType::kMetal_BackendType);

    Rice::define_enum_under<ui::VirtualDirectoryType>("VirtualDirectoryType", m)
        .define_value("UserHome", ui::VirtualDirectoryType::kUserHome)
        .define_value("Desktop", ui::VirtualDirectoryType::kDesktop)
        .define_value("Documents", ui::VirtualDirectoryType::kDocuments)
        .define_value("Pictures", ui::VirtualDirectoryType::kPictures)
        .define_value("Music", ui::VirtualDirectoryType::kMusic)
        .define_value("Videos", ui::VirtualDirectoryType::kVideos)
        .define_value("Downloads", ui::VirtualDirectoryType::kDownloads);

    Rice::define_enum_under<ui::ModifierKey>("ModifierKey", m)
        .define_value("NoModifier", ui::kNone)
        .define_value("Shift", ui::kShift)
        .define_value("Control", ui::kControl)
        .define_value("Alt", ui::kAlt)
        .define_value("Win", ui::kWin)
        .define_value("FirstPress", ui::kFirstPress)
        .define_value("IsSystemKey", ui::kIsSystemKey);

    Rice::define_enum_under<ui::EstimateImageType>("EstimateImageType", m)
        .define_value("Both", ui::EstimateImageType::kBoth)
        .define_value("WidthOnly", ui::EstimateImageType::kWidthOnly)
        .define_value("HeightOnly", ui::EstimateImageType::kHeightOnly);

    Rice::define_enum_under<ui::StateImageType>("StateImageType", m)
        .define_value("Bk", ui::kStateImageBk)
        .define_value("Fore", ui::kStateImageFore)
        .define_value("SelectedBk", ui::kStateImageSelectedBk)
        .define_value("SelectedFore", ui::kStateImageSelectedFore)
        .define_value("PartSelectedBk", ui::kStateImagePartSelectedBk)
        .define_value("PartSelectedFore", ui::kStateImagePartSelectedFore);

    Rice::define_enum_under<ui::AnimationImagePos>("AnimationImagePos", m)
        .define_value("FrameFirst", ui::AnimationImagePos::kFrameFirst)
        .define_value("FrameCurrent", ui::AnimationImagePos::kFrameCurrent)
        .define_value("FrameLast", ui::AnimationImagePos::kFrameLast);

    Rice::define_enum_under<ui::ColorAdjustMode>("ColorAdjustMode", m)
        .define_value("ARGB_A", ui::ColorAdjustMode::kMode_ARGB_A)
        .define_value("ARGB_R", ui::ColorAdjustMode::kMode_ARGB_R)
        .define_value("ARGB_G", ui::ColorAdjustMode::kMode_ARGB_G)
        .define_value("ARGB_B", ui::ColorAdjustMode::kMode_ARGB_B)
        .define_value("HSV_H", ui::ColorAdjustMode::kMode_HSV_H)
        .define_value("HSV_S", ui::ColorAdjustMode::kMode_HSV_S)
        .define_value("HSV_V", ui::ColorAdjustMode::kMode_HSV_V)
        .define_value("HSL_H", ui::ColorAdjustMode::kMode_HSL_H)
        .define_value("HSL_S", ui::ColorAdjustMode::kMode_HSL_S)
        .define_value("HSL_L", ui::ColorAdjustMode::kMode_HSL_L);

    Rice::define_enum_under<ui::TabBox::FadeSwitchType>("TabBoxFadeSwitchType", m)
        .define_value("NoFade", ui::TabBox::FadeSwitchType::kNone)
        .define_value("FadeInOutX", ui::TabBox::FadeSwitchType::kFadeInOutX)
        .define_value("FadeInOut", ui::TabBox::FadeSwitchType::kFadeInOut);

    Rice::define_enum_under<ui::ListCtrlHeaderItem::SortMode>("ListCtrlHeaderItemSortMode", m)
        .define_value("NoSort", ui::ListCtrlHeaderItem::SortMode::kNone)
        .define_value("Up", ui::ListCtrlHeaderItem::SortMode::kUp)
        .define_value("Down", ui::ListCtrlHeaderItem::SortMode::kDown);

    // ---- the value types those APIs take and return ----------------------

    {
        auto cls = Rice::define_class_under<ui::UiRectF>(m, "UiRectF");
        cls.define_constructor(Rice::Constructor<ui::UiRectF>());
        cls.define_constructor(Rice::Constructor<ui::UiRectF, float, float, float, float>(),
                               Rice::Arg("left"), Rice::Arg("top"), Rice::Arg("right"),
                               Rice::Arg("bottom"));
        cls.define_attr("left", &ui::UiRectF::left);
        cls.define_attr("top", &ui::UiRectF::top);
        cls.define_attr("right", &ui::UiRectF::right);
        cls.define_attr("bottom", &ui::UiRectF::bottom);
        cls.define_method("==", [](ui::UiRectF& a, ui::UiRectF& b) -> bool {
            return a.left == b.left && a.top == b.top && a.right == b.right
                && a.bottom == b.bottom;
        });
    }

    // UiEstInt packs its type and value into a single word as bit-fields, and a
    // bit-field has no address for Rice to take. So this one goes through the
    // accessors dui provides, which read better than the raw fields anyway: for a
    // stretch the "value" is a percentage, not a length.
    Rice::define_enum_under<ui::UiEstInt::Type>("UiEstIntType", m)
        .define_value("Int32", ui::UiEstInt::Type::Int32)
        .define_value("Stretch", ui::UiEstInt::Type::Stretch);

    {
        auto cls = Rice::define_class_under<ui::UiEstInt>(m, "UiEstInt");
        cls.define_constructor(Rice::Constructor<ui::UiEstInt>());
        cls.define_constructor(Rice::Constructor<ui::UiEstInt, int32_t>(),
                               Rice::Arg("value"));
        cls.define_method("type", [](ui::UiEstInt& self) -> ui::UiEstInt::Type {
            return self.IsStretch() ? ui::UiEstInt::Type::Stretch
                                    : ui::UiEstInt::Type::Int32;
        });
        cls.define_method("is_stretch", [](ui::UiEstInt& self) -> bool {
            return self.IsStretch();
        });
        cls.define_method("is_int32", [](ui::UiEstInt& self) -> bool {
            return self.IsInt32();
        });
        cls.define_method("is_valid", [](ui::UiEstInt& self) -> bool {
            return self.IsValid();
        });
        cls.define_method("get_int32", [](ui::UiEstInt& self) -> int32_t {
            return self.GetInt32();
        }, "The value; 0 when it is a stretch.");
        cls.define_method("set_int32", [](ui::UiEstInt& self, int32_t value) {
            self.SetInt32(value);
        }, Rice::Arg("value"));
        cls.define_method("get_stretch_percent", [](ui::UiEstInt& self) -> int32_t {
            return self.GetStretchPercentValue();
        }, "The share of the parent, 1-100. 0 when it is not a stretch.");
        cls.define_method("set_stretch", [](ui::UiEstInt& self) {
            self.SetStretch();
        });
        cls.define_method("set_stretch_percent", [](ui::UiEstInt& self, int32_t percent) {
            self.SetStretch(percent);
        }, Rice::Arg("percent"));
        cls.define_method("==", [](ui::UiEstInt& a, ui::UiEstInt& b) -> bool {
            return a.Equals(b);
        });
        cls.define_method("to_s", [](ui::UiEstInt& self) -> std::string {
            return self.IsStretch()
                       ? "<dui.UiEstInt stretch "
                             + std::to_string(self.GetStretchPercentValue()) + "%>"
                       : "<dui.UiEstInt " + std::to_string(self.GetInt32()) + ">";
        });
    }

    {
        auto cls = Rice::define_class_under<ui::UiFixedSize>(m, "UiFixedSize");
        cls.define_constructor(Rice::Constructor<ui::UiFixedSize>());
        cls.define_attr("cx", &ui::UiFixedSize::cx);
        cls.define_attr("cy", &ui::UiFixedSize::cy);
    }

    {
        auto cls = Rice::define_class_under<ui::UiEstSize>(m, "UiEstSize");
        cls.define_constructor(Rice::Constructor<ui::UiEstSize>());
        cls.define_attr("cx", &ui::UiEstSize::cx);
        cls.define_attr("cy", &ui::UiEstSize::cy);
    }

    // UiFont carries a name, a size and three style flags. Its name field is a UiString,
    // which Rice has no caster for, so it goes through std::string -- which is what
    // UiString holds anyway (all of dui's strings are UTF-8 std::string on every
    // platform).
    {
        auto cls = Rice::define_class_under<ui::UiFont>(m, "UiFont");
        cls.define_constructor(Rice::Constructor<ui::UiFont>());
        cls.define_method("font_name", [](ui::UiFont& self) -> std::string {
            return self.m_fontName.c_str();
        }, "The font's name; empty means none is included.");
        cls.define_method("font_name=", [](ui::UiFont& self, const std::string& name) {
            self.m_fontName = name;
        }, Rice::Arg("name"));
        cls.define_attr("font_size", &ui::UiFont::m_fontSize);
        cls.define_attr("bold", &ui::UiFont::m_bBold);
        cls.define_attr("underline", &ui::UiFont::m_bUnderline);
        cls.define_attr("italic", &ui::UiFont::m_bItalic);
        cls.define_attr("strike_out", &ui::UiFont::m_bStrikeOut);
        cls.define_method("to_s", [](ui::UiFont& self) -> std::string {
            return std::string("<dui.UiFont(") + self.m_fontName.c_str() + " "
                 + std::to_string(self.m_fontSize) + ")>";
        });
        cls.define_method("==", [](ui::UiFont& a, ui::UiFont& b) -> bool {
            return a.m_fontName == b.m_fontName && a.m_fontSize == b.m_fontSize
                && a.m_bBold == b.m_bBold && a.m_bUnderline == b.m_bUnderline
                && a.m_bItalic == b.m_bItalic && a.m_bStrikeOut == b.m_bStrikeOut;
        });
    }
}

} // namespace dui_ruby
