# frozen_string_literal: true

# Which C++ types a generated binding can accept, and what they become.
#
# Binding every public method of every control means handling the ~130 distinct types
# dui uses in signatures. Most are trivial -- a bool, an int, a string. The rest fall
# into three groups:
#
#   * types Rice converts on its own, passed through unchanged;
#   * dui types the bindings register (ext/bind_types.cpp), qualified and passed by
#     const reference where dui does;
#   * everything else, which is skipped.
#
# A Ruby port of pydui's type table. gen_bindings.rb's classify() carries the
# final say on a signature; the sets here are the type vocabulary it works from.

require "set"

module DuiTypes
  # Rice has casters for these already.
  NATIVE = Set.new(%w[
    bool int int32_t uint32_t uint8_t int8_t int16_t uint16_t
    int64_t uint64_t size_t float double std::string
    std::string::value_type
  ])

  # Registered as Rice classes in ext/bind_types.cpp or a feature binding. Qualified
  # with ui:: on the way out, since the generated code names types fully.
  VALUE_TYPES = Set.new(%w[
    UiRect UiSize UiPoint UiMargin UiPadding UiFixedInt
    UiPointF UiSize64 UiColor
    UiRectF UiFixedSize UiEstSize UiEstInt UiFont
    UiFixedIntType UiEstIntType
    HorAlignType VerAlignType CursorType ControlStateType
    LayoutType EventType AnimationType EasingFunctionType
    ListCtrlType ListCtrlSubItemSortFlag RenderBackendType
    VirtualDirectoryType ModifierKey EstimateImageType StateImageType
    AnimationImagePos ColorAdjustMode
    PropertyGridPropertyType
    FilePath
    FileDialog::FileType
    ListCtrlColumn ListCtrlItemData ListCtrlSubItemData
    ListCtrlCompareParam ListCtrlSubItemData2
  ])

  # Registered as Rice classes in ext/bind_layout.cpp. Like the controls these travel
  # as pointers, since a layout belongs to whichever container installed it.
  LAYOUT_TYPES = Set.new(%w[
    Layout HLayout VLayout GridLayout
    HFlowLayout VFlowLayout HTileLayout VTileLayout
  ])

  # Enums declared inside a class. A nested enum is spelled two ways: outside the
  # owning class dui qualifies it, inside it the enum is in scope and dui writes it
  # bare. The value is always the fully qualified name.
  NESTED_ENUMS = {
    "Shadow::ShadowType" => "Shadow::ShadowType",
    "UiFixedInt::Type" => "UiFixedInt::Type",
    "DateTime::EditFormat" => "DateTime::EditFormat",
    "EditFormat" => "DateTime::EditFormat",
    "Combo::ComboType" => "Combo::ComboType",
    "ComboType" => "Combo::ComboType",
    "TabBox::FadeSwitchType" => "TabBox::FadeSwitchType",
    "FadeSwitchType" => "TabBox::FadeSwitchType",
    "ListCtrlHeaderItem::SortMode" => "ListCtrlHeaderItem::SortMode",
    "SortMode" => "ListCtrlHeaderItem::SortMode"
  }.freeze

  # Entries in dui's own control factory, so a pointer to one is just another object
  # the bindings know how to pass.
  CONTROL_TYPES = Set.new(%w[Control Box Window WindowBase WindowImplBase])

  # Explicitly refused, with the reason, so a skip report says something useful.
  REFUSED = {
    "std::wstring" => "wide strings: these bindings are UTF-8 throughout",
    "const std::wstring" => "wide strings: these bindings are UTF-8 throughout",
    "WPARAM" => "platform message parameter, meaningless from Ruby",
    "LPARAM" => "platform message parameter, meaningless from Ruby",
    "DWORD" => "Windows-only type",
    "UINT" => "Windows-only type",
    "IRender" => "internal rendering interface",
    "EventCallback" => "bound as attach_* methods instead",
    "EventCallbackID" => "bound as attach_* methods instead",
    "StdClosure" => "a C++ closure; use post_to_ui instead",
    "EventArgs" => "passed to handlers, not taken by setters"
  }.freeze

  # `(base name, leading decoration, trailing * and &)`.
  #
  # The suffix is kept verbatim because a reference and a pointer are not
  # interchangeable here: dui writes `const UiSize&` far more often than `UiSize*`, and
  # turning the first into the second does not compile.
  def self.strip_type(cxx_type)
    decoration = +""
    text = cxx_type.strip
    loop do
      if text.start_with?("const ")
        text = text[6..].strip
        decoration << "const "
      elsif text.start_with?("class ") || text.start_with?("struct ")
        text = text.split(" ", 2)[1].strip
      elsif text.start_with?("enum ")
        text = text[5..].strip
      else
        break
      end
    end

    suffix = +""
    while text.end_with?("*") || text.end_with?("&")
      suffix = text[-1] + suffix
      text = text[0...-1].strip
    end

    [text, decoration, suffix]
  end

  # Why a type could not be converted, for the skip report.
  def self.refusal_reason(cxx_type, _control_names)
    base, = strip_type(cxx_type)
    return REFUSED[base] if REFUSED.key?(base)
    return "template or container type" if cxx_type.include?("<")
    return "nested or qualified type" if cxx_type.include?("::")
    return REFUSED.get(base, "unsupported") if REFUSED.key?(base) || base == "void"
    "no converter"
  end
end
