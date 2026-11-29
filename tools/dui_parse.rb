# frozen_string_literal: true

# Parsers for the dui source tree.
#
# The bindings are generated from dui's own sources rather than hand-written, because
# dui has over a hundred bindable control classes and the list changes as the library
# grows. Each parser here reads one authoritative table and asserts a hard count, so
# that a change in dui shows up as a build-time failure rather than as bindings that
# are quietly missing a class.
#
# This is a direct Ruby port of pydui's parser, so both projects read dui's
# declarations the same way. Nothing here writes anything; gen_bindings.rb consumes it.

require "set"

module DuiParse
  #    #define  DUI_CTR_OPTIONBOX   ("OptionBox")
  # Indented, and with more than one space after `#define`, in the real file.
  MACRO_RE = /^\s*#define\s+(DUI_CTR_[A-Z0-9_]+)\s+\("([^"]*)"\)/

  # {DUI_CTR_BOX,  [](Window* pWindow) { return new Box(pWindow); }},
  FACTORY_ENTRY_RE = /\{\s*(DUI_CTR_[A-Z0-9_]+)\s*,\s*\[\]\s*\(\s*Window\s*\*\s*\w+\s*\)\s*\{\s*return\s+new\s+([A-Za-z_]\w*)\s*\(/

  # Expected sizes, from the dui revision these bindings were generated against. A
  # mismatch means dui changed: re-run the generator and review the diff rather than
  # editing these numbers, which exist to make the change loud.
  EXPECTED_MACROS = 131
  EXPECTED_FACTORY_ENTRIES = 115

  # A dui table did not parse, or did not have the expected shape.
  class SourceError < RuntimeError; end

  # One entry of dui's control factory.
  ControlClass = Struct.new(:type_name, :cxx_name) do
    def qualified
      "ui::#{cxx_name}"
    end
  end

  # DUI_CTR_* macro name -> the class-name string it expands to.
  def self.read_macros(defs_header)
    text = File.read(defs_header, encoding: "UTF-8")
    macros = text.scan(MACRO_RE).to_h
    if macros.size != EXPECTED_MACROS
      raise SourceError,
            "#{defs_header}: parsed #{macros.size} DUI_CTR_* macros, expected " \
            "#{EXPECTED_MACROS}. dui's control list changed -- regenerate and review."
    end
    macros
  end

  # The text of the createControlMap initializer.
  #
  # Sliced by brace depth rather than by a closing-pattern regex, because the file
  # contains further DUI_CTR_* uses elsewhere and a lazy match would stop early.
  def self.extract_factory_map(text)
    marker = "createControlMap"
    start = text.index(marker)
    raise SourceError, "createControlMap not found in WindowBuilder.cpp" if start.nil?

    open_brace = text.index("{", text.index("=", start))
    raise SourceError, "createControlMap initializer not found" if open_brace.nil?

    depth = 0
    index = open_brace
    while index < text.length
      char = text[index]
      if char == "{"
        depth += 1
      elsif char == "}"
        depth -= 1
        return text[open_brace..index] if depth.zero?
      end
      index += 1
    end
    raise SourceError, "createControlMap initializer is not brace-balanced"
  end

  # dui's control factory, in source order.
  #
  # This is the authoritative list of what can be constructed and what it is called:
  # the map keys are the same strings Control::GetType() returns and the same ones XML
  # uses for the class attribute. Note it is a function-local static inside a private
  # method, so it cannot be enumerated at runtime -- parsing is the only way.
  def self.read_factory(window_builder, macros)
    text = File.read(window_builder, encoding: "UTF-8")
    entries = extract_factory_map(text).scan(FACTORY_ENTRY_RE)

    if entries.size != EXPECTED_FACTORY_ENTRIES
      raise SourceError,
            "#{window_builder}: parsed #{entries.size} factory entries, expected " \
            "#{EXPECTED_FACTORY_ENTRIES}. dui's control list changed -- regenerate " \
            "and review."
    end

    classes = []
    seen = Set.new
    entries.each do |macro, cxx_name|
      unless macros.key?(macro)
        raise SourceError, "#{macro} is used by the factory but never defined in dui_defs.h"
      end
      type_name = macros[macro]
      if seen.include?(type_name)
        raise SourceError, "duplicate control type name #{type_name.inspect}"
      end
      seen << type_name
      classes << ControlClass.new(type_name, cxx_name)
    end
    classes
  end

  # ---------------------------------------------------------------------------
  # C++ type hierarchy
  #
  # dui builds most of its controls from CRTP mixins, so the class a factory entry
  # constructs is often a typedef of a template instantiation:
  #
  #     template<typename T = Control> class LabelTemplate : public T, public LabelOwner;
  #     typedef LabelTemplate<Control> Label;
  #     typedef ButtonTemplate<Control> Button;      // ButtonTemplate : LabelTemplate<T>
  #
  # Resolving "what is Button's base?" therefore means expanding typedefs, substituting
  # template arguments, and mapping instantiations back to the names dui actually
  # exposes. Discarding the arguments at any step loses the substitution and leaks a
  # bare "T" as if it were a class name, so TypeRef carries them the whole way.
  # ---------------------------------------------------------------------------

  TYPEDEF_RE = /typedef\s+(\w+)\s*<([^<>]*(?:<[^<>]*>[^<>]*)*)>\s*(\w+)\s*;/
  CLASS_KEYWORD_RE = /\b(?:class|struct)\s+(?:\w+_API\s+)?(\w+)\s*(?::([^{;]+))?\{/

  # Bases that exist in C++ but have no place in the Ruby API: internal interfaces,
  # and the weak-callback root that PlaceHolder inherits virtually.
  SKIPPED_BASES = Set.new(%w[
    SupportWeakCallback PlaceHolder IListBoxOwner IListBoxItem IListCtrlViewItem
    INativeWindow LabelOwner
  ])

  # A type as written: a name plus any template arguments.
  TypeRef = Struct.new(:name, :args) do
    def key
      args.empty? ? name : "#{name}<#{args.join(",")}>"
    end
  end

  # Split on commas that are not inside angle brackets.
  def self.split_top_level(text)
    parts = []
    depth = 0
    current = +""
    text.each_char do |char|
      depth += 1 if char == "<"
      depth -= 1 if char == ">"
      if char == "," && depth.zero?
        parts << current
        current = +""
      else
        current << char
      end
    end
    parts << current unless current.strip.empty?
    parts.map(&:strip).reject(&:empty?)
  end

  def self.parse_type_ref(text)
    text = text.strip
    match = text.match(/\A(\w+)\s*(?:<(.+)>)?\z/m)
    return nil if match.nil?

    name, args = match[1], match[2]
    TypeRef.new(name, args ? split_top_level(args) : [])
  end

  # Base types from a `: public A, public B<T>` clause.
  #
  # SKIPPED_BASES is deliberately not applied here. Those interfaces are not bindable,
  # but they are how a class acquires a capability: LabelOwner is what gives a control
  # its text API, so deciding whether to bind set_text means seeing it in the graph.
  # The filtering happens where a base is chosen instead.
  def self.parse_base_clause(clause)
    bases = []
    split_top_level(clause).each do |part|
      part = part.strip.sub(/\A(?:public|protected|private)\s+/, "")
      part = part.strip.sub(/\Avirtual\s+/, "").strip
      ref = parse_type_ref(part)
      bases << ref unless ref.nil?
    end
    bases
  end

  # The C++ inheritance graph, flattened enough to answer "what is X's base?".
  class Hierarchy
    attr_reader :typedefs, :bases, :templates, :instantiations

    def initialize(typedefs:, bases:, templates:, instantiations:)
      @typedefs = typedefs            # alias -> the template instantiation it names
      @bases = bases                  # class -> its direct bases
      @templates = templates          # template -> (parameter names, direct bases)
      @instantiations = instantiations # (template, args) -> the alias naming it
    end

    # The nearest ancestor that is itself one of `registered`.
    #
    # Breadth-first, so a nearer ancestor wins: Button must resolve to Label rather
    # than to Control, or its bindings would lose the text methods.
    def base_of(cxx_name, registered)
      queue = [TypeRef.new(cxx_name, [])]
      seen = Set.new
      until queue.empty?
        ref = queue.shift
        next if seen.include?(ref.key)
        seen << ref.key
        expand(ref).each do |parent|
          named = name_of(parent)
          return named if !named.nil? && registered.include?(named) && named != cxx_name
          queue << parent
        end
      end
      nil
    end

    # The name this type is known by, if it is a name at all.
    #
    # An instantiation that has a typedef resolves to the alias, so
    # LabelTemplate<Control> answers "Label" -- which is what a base declaration needs.
    def name_of(ref)
      return @instantiations[ref.key] unless ref.args.empty?
      ref.name
    end

    # Every ancestor's name, registered or not.
    #
    # Used to answer capability questions -- does this control carry the LabelOwner
    # text interface, is it a container -- which follow the real C++ hierarchy even
    # through classes that have no Ruby counterpart of their own.
    def ancestors(cxx_name)
      found = Set.new
      queue = [TypeRef.new(cxx_name, [])]
      seen = Set.new
      until queue.empty?
        ref = queue.shift
        key = ref.key
        next if seen.include?(key)
        seen << key
        expand(ref).each do |parent|
          found << parent.name unless found.include?(parent.name)
          queue << parent
        end
      end
      found
    end

    # Whether `target` is anywhere in this type's hierarchy.
    #
    # Unlike ancestors(), this follows typedefs and reports the name they resolve to
    # as well.
    def reaches(cxx_name, target)
      seen = Set.new
      queue = [TypeRef.new(cxx_name, [])]
      until queue.empty?
        ref = queue.shift
        next if seen.include?(ref.key)
        seen << ref.key

        return true if ref.name == target
        if ref.args.empty? && @typedefs.key?(ref.name)
          resolved = @typedefs[ref.name]
          return true if resolved.name == target
          queue << resolved
        end
        expand(ref).each do |parent|
          return true if parent.name == target
          queue << parent
        end
      end
      false
    end

    # Ancestors nearest-first, as C++ name lookup would see them.
    def ancestor_chain(cxx_name)
      ordered = []
      seen = Set.new
      queue = [TypeRef.new(cxx_name, [])]
      until queue.empty?
        ref = queue.shift
        next if seen.include?(ref.key)
        seen << ref.key
        expand(ref).each do |parent|
          ordered << parent.name unless ordered.include?(parent.name)
          queue << parent
        end
      end
      ordered
    end

    # The direct bases of `ref`, with template arguments substituted.
    def expand(ref)
      ref = @typedefs[ref.name] if ref.args.empty? && @typedefs.key?(ref.name)

      template = @templates[ref.name]
      return Array(@bases[ref.name]) if template.nil?

      parameters, template_bases = template
      mapping = parameters.zip(ref.args).to_h
      template_bases.map { |base| substitute(base, mapping) }
    end

    private

    # Substitute inside the arguments too: LabelTemplate<InheritType> with
    # InheritType=Control has to become LabelTemplate<Control>, or the lookup in
    # `instantiations` misses and the name is lost.
    def substitute(base, mapping)
      name = mapping.fetch(base.name, base.name)
      args = base.args.map { |arg| mapping.fetch(arg, arg) }
      TypeRef.new(name, args)
    end
  end

  # Template parameter names, if a `template<...>` clause immediately precedes.
  #
  # "Immediately" is the point: a plain `class X : public Y` further down a file must
  # not be mistaken for a template because some earlier declaration had parameters.
  def self.template_parameters_before(text, position)
    prefix = text[0...position]
    last = nil
    prefix.scan(/template\s*<([^<>]*(?:<[^<>]*>[^<>]*)*)>/) do
      last = Regexp.last_match
    end
    return nil if last.nil? || !prefix[last.end(0)..].strip.empty?

    split_top_level(last[1]).reject { |part| part.strip.empty? }.map do |part|
      part.split("=")[0].strip.split(" ")[-1]
    end
  end

  CLASS_KEYWORD_WITH_KIND_RE = /\b(class|struct)\s+(?:\w+_API\s+)?(\w+)\s*(?::([^{;]+))?\{/

  def self.class_body(text, open_brace)
    depth = 0
    index = open_brace
    while index < text.length
      char = text[index]
      if char == "{"
        depth += 1
      elsif char == "}"
        depth -= 1
        return text[(open_brace + 1)...index] if depth.zero?
      end
      index += 1
    end
    text[(open_brace + 1)..]
  end

  #    void AttachClick(const EventCallback& callback, EventCallbackID callbackID = 0)
  # On Control these are inline, with the event constant in the body; on WindowBase they
  # are declarations whose definitions live in the .cpp. The character after the
  # parameter list says which kind each one is -- `{` means the body is right there,
  # `;` means it is defined in a .cpp somewhere, if at all.
  ATTACH_RE = /^[ \t]+void\s+(Attach\w+)\s*\(\s*const\s+EventCallback\s*&[^;{]*?\)\s*(\{|;)/

  # `(method name, defined inline)` for each Attach* declared in a header.
  #
  # The distinction matters because an inline method has no symbol in the archive:
  # checking it against the symbol table would report every one of Control's binders as
  # missing, when in fact they are defined a few lines up.
  def self.read_event_methods(header)
    text = stripped_source(header)
    text.scan(ATTACH_RE).map { |name, tail| [name, tail == "{"] }
  end

  # Which of these method names actually have a definition in dui's sources.
  #
  # A header declaration is not a promise. dui declares
  # WindowBase::AttachWindowDisplayScaleChangedMsg and never defines it anywhere, so
  # binding it produces an extension module that fails to *load* -- the link succeeds
  # because the bundle links with dynamic lookup, and the missing symbol only surfaces
  # when the interpreter resolves it.
  #
  # This scans dui/src rather than the host's libdui.a: generation has to be possible
  # for every target platform from one checkout, and a symbol table belongs to the host
  # that built it. A declared-but-unimplemented method appears in no .cpp, which is the
  # whole discriminator. Verified against `nm -g libdui.a` on macOS: identical sets for
  # every event binder.
  def self.read_implemented_methods(dui_src, candidates)
    return Set.new if candidates.empty?

    sources = Dir.glob(File.join(dui_src, "src", "**", "*.{cpp,cc,cxx,mm}")).sort
    text = sources.map { |path| strip_comments(File.read(path, encoding: "UTF-8")) }.join("\n")
    candidates.select { |name| text.match?(/\b#{Regexp.escape(name)}\s*\(/) }.to_set
  end

  # Attach* event binders declared by each class, keyed by the declaring class.
  #
  # Separate from read_event_methods, which only looks at Control.h and WindowBase.h
  # for the two *shared* sets. Plenty of classes declare their own on top of those --
  # HyperLink::AttachLinkClick, Slider::AttachValueChanged, RichEdit::AttachTextChanged
  # and twenty-odd on ListCtrl.
  def self.read_class_event_methods(include_root, headers, defined)
    per_class = {}
    headers.sort.each do |header|
      raw = apply_platform_guards(stripped_source(header), defined)
      raw.to_enum(:scan, CLASS_KEYWORD_WITH_KIND_RE).each do
        match = Regexp.last_match
        class_name = match[2]
        found = class_body(raw, match.end(0) - 1).scan(ATTACH_RE)
        next if found.empty?

        existing = (per_class[class_name] ||= [])
        found.each do |name, _inline|
          existing << name unless existing.include?(name)
        end
      end
    end
    per_class
  end

  # `(name, value)` for each enumerator of a plain enum, in source order.
  #
  # Values may be implicit (the previous one plus one) or an explicit expression; the
  # expression is kept as written and handed to the C++ compiler, which is the only
  # thing that can evaluate dui's `kEventLast = kEventNone - 1` style entries.
  def self.read_enum_values(header, enum_name)
    text = stripped_source(header)
    match = text.match(/enum\s+#{Regexp.escape(enum_name)}\s*(?::\s*\w+)?\s*\{/)
    return [] if match.nil?

    depth = 0
    ending = text.length
    index = match.end(0) - 1
    while index < text.length
      char = text[index]
      if char == "{"
        depth += 1
      elsif char == "}"
        depth -= 1
        if depth.zero?
          ending = index
          break
        end
      end
      index += 1
    end
    body = text[match.end(0)...ending]

    values = []
    body.split(",").each do |entry|
      entry = entry.strip
      next if entry.empty?

      name, _separator, value = entry.partition("=")
      name = name.strip
      next unless name.match?(/\A\w+\z/)
      values << [name, value.strip]
    end
    values
  end

  # AttachRButtonDown -> attach_r_button_down, SetBkIconID -> set_bk_icon_id.
  #
  # The second pattern keeps an acronym together: splitting on every capital would
  # turn SetBkIconID into set_bk_icon_i_d.
  def self.camel_to_snake(name)
    name.gsub(/(?<=[a-z0-9])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])/, "_").downcase
  end

  # (class, method) -> the access specifier dui declared it under.
  #
  # Some containers make a method non-public on purpose. TreeView, for instance, puts
  # AddItem in a private section with the comment "intentionally made private to
  # indicate that they are forbidden; the related functions in TreeNode should be used
  # instead". Binding it anyway -- which is what calling through the Box base would do
  # -- would skip TreeView's own bookkeeping, so those methods are left out.
  def self.read_declared_access(include_root)
    declared = {}
    container_methods = %w[AddItem AddItemAt RemoveItem RemoveItemAt RemoveAllItems]

    Dir.glob(File.join(include_root, "**", "*.h")).sort.each do |header|
      text = blank_class_bodies(stripped_source(header))
      raw = stripped_source(header)
      text.to_enum(:scan, CLASS_KEYWORD_WITH_KIND_RE).each do
        match = Regexp.last_match
        kind, name = match[1], match[2]
        body = class_body(raw, match.end(0) - 1)
        # A class body starts private; a struct body starts public.
        access = kind == "class" ? "private" : "public"
        body.each_line do |line|
          stripped = line.strip
          if ["public:", "private:", "protected:"].include?(stripped)
            access = stripped[0...-1]
            next
          end
          container_methods.each do |method|
            declared[[name, method]] = access if stripped.match?(/\b#{method}\s*\(/)
          end
        end
      end
    end
    declared
  end

  # Classes that declare a public SetText of their own -> whether it has a ToString.
  #
  # Separate from LabelOwner, which is the interface most controls get their text API
  # through. RichText is the exception: it declares `bool SetText(const std::string&,
  # bool bRedraw)` directly on the template, so a check that only looks for LabelOwner
  # leaves it with no way to set its content at all.
  def self.read_text_declarations(include_root)
    declaring = {}
    Dir.glob(File.join(include_root, "**", "*.h")).sort.each do |header|
      raw = stripped_source(header)
      raw.to_enum(:scan, CLASS_KEYWORD_WITH_KIND_RE).each do
        match = Regexp.last_match
        kind, name = match[1], match[2]
        body = class_body(raw, match.end(0) - 1)

        # Both flags are collected in one pass over the body and combined afterwards:
        # ToString can be declared above or below SetText, so deciding on the fly
        # would depend on source order.
        has_set_text = false
        has_to_string = false
        access = kind == "class" ? "private" : "public"
        body.each_line do |line|
          stripped = line.strip
          if ["public:", "private:", "protected:"].include?(stripped)
            access = stripped[0...-1]
          elsif access == "public"
            if stripped.match?(/\bSetText\s*\(\s*const std::string/)
              has_set_text = true
            elsif stripped.match?(/\bToString\s*\(\s*\)\s*const/)
              has_to_string = true
            end
          end
        end
        declaring[name] = (declaring.fetch(name, false) || has_to_string) if has_set_text
      end
    end
    declaring
  end

  COND_RE = /^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$/
  DEFINED_RE = /defined\s*\(?\s*(\w+)\s*\)?/
  INCLUDE_RE = /^\s*#\s*include\s+"([^"]+)"/

  # Evaluate the subset of #if conditions dui uses, keeping code when unsure.
  #
  # dui's guards are almost entirely `defined(X)`, `!`, `&&` and `||` over platform and
  # feature macros, plus bare feature switches such as `#if (DUI_WAYLAND)`. A macro the
  # target does not define is 0 -- that is what makes X11 and Wayland generate different
  # bindings rather than both at once. Anything more elaborate (comparisons, arithmetic,
  # __has_include) is treated as true, which errs towards parsing a declaration that may
  # not be compiled; a duplicate binding is easier to notice than a missing one.
  def self.eval_condition(rest, defined)
    expression = rest.strip.gsub(DEFINED_RE) do
      defined.include?(Regexp.last_match[1]) ? "1" : "0"
    end
    return true if expression.empty?
    # Comparisons and arithmetic are not modelled: keep the block rather than guess.
    return true unless expression.match?(/\A[\s0-9A-Za-z_()!&|]*\z/)

    expression = expression.gsub(/[A-Za-z_]\w*/) do |identifier|
      if ["true", "false"].include?(identifier)
        identifier
      elsif defined.include?(identifier)
        "1"
      else
        "0"
      end
    end

    # Replace the 1/0 values with booleans: Ruby treats 0 as truthy, the C preprocessor
    # does not, and the expression is boolean algebra over macro values.
    ruby_expression = expression
                      .gsub(/\b0\b/, "false")
                      .gsub(/\b1\b/, "true")
                      .gsub("||", " or ")
                      .gsub("&&", " and ")
                      .gsub("!", " not ")
    begin
      value = eval(ruby_expression) # rubocop:disable Security/Eval -- internal expression
      value == true
    rescue StandardError, ScriptError
      true
    end
  end

  # Blank the regions the target platform does not compile.
  #
  # dui dispatches whole classes by platform -- RichEdit.h includes one of three
  # implementation headers depending on DUI_BUILD_FOR_*. Without this, every variant's
  # methods get attributed to the same class name, and the bindings reference members
  # that the build never compiled.
  def self.apply_platform_guards(text, defined)
    out = text.chars
    stack = [] # [active, taken-so-far]
    position = 0

    text.lines.each do |line|
      match = COND_RE.match(line)
      if match
        directive = match[1]
        rest = match[2]
        case directive
        when "if", "ifdef", "ifndef"
          active =
            if directive == "ifdef"
              defined.include?(rest.strip)
            elsif directive == "ifndef"
              !defined.include?(rest.strip)
            else
              eval_condition(rest, defined)
            end
          stack << [active, active]
        when "elif"
          unless stack.empty?
            frame = stack[-1]
            if frame[1]
              frame[0] = false
            else
              frame[0] = eval_condition(rest, defined)
              frame[1] = frame[1] || frame[0]
            end
          end
        when "else"
          unless stack.empty?
            frame = stack[-1]
            frame[0] = !frame[1]
            frame[1] = true
          end
        when "endif"
          stack.pop unless stack.empty?
        end
      elsif stack.any? { |frame| !frame[0] }
        range = position...(position + line.length)
        range.each do |index|
          out[index] = " " unless out[index] == "\n"
        end
      end
      position += line.length
    end

    out.join
  end

  # Headers actually included from `entry`, following platform guards.
  #
  # The point is the include lines inside a guarded block: dui's dispatcher headers
  # name all three platform implementations, and only one of them is compiled.
  def self.reachable_headers(include_root, entry, defined)
    seen = Set.new
    queue = [entry]

    until queue.empty?
      path = queue.pop
      next if seen.include?(path) || !File.file?(path)
      seen << path

      text = apply_platform_guards(stripped_source(path), defined)
      text.scan(INCLUDE_RE).each do |target,|
        # dui headers are included as "dui/..." from the include root, and as bare
        # names relative to the includer.
        [File.join(include_root, target),
         File.join(File.dirname(path), target)].each do |candidate|
          if File.file?(candidate)
            queue << candidate
            break
          end
        end
      end
    end

    seen
  end

  # One public method declaration inside a class body.
  MethodDecl = Struct.new(:name, :returns, :params, :is_const, :is_static)

  # A class-level member, at the four-space indent dui's headers use. Templates,
  # typedefs and using-declarations are not methods; constructors and destructors start
  # with the class name or a tilde, and are excluded by requiring an upper-case name.
  #
  # The tail is `;` (a declaration), `{` (an inline body on the same line) or the end
  # of the line -- the last one matters because dui writes some inline bodies with the
  # brace on the *next* line.
  METHOD_DECL_RE = /^(?<indent>\s{4})(?!template|typedef|using|friend|enum|struct|class|public|private|protected)(?<static>static\s+)?(?<ret>[A-Za-z_][\w:<>,\s\*&]*?)\s+(?<name>[A-Z]\w+)\s*\((?<params>[^;{]*)\)\s*(?<const>const\b)?\s*(?:noexcept\b)?\s*(?<tail>[;{=]|$)/

  # Class-body lines, with declarations that span lines collapsed onto one.
  #
  # dui wraps long parameter lists, so a line-based scan would drop signatures like
  # `virtual void SetStyle(const std::string& a,` / `int32_t b);`. Lines are joined
  # until the parentheses balance.
  def self.join_continued_declarations(body)
    joined = []
    pending = +""
    depth = 0
    body.lines(chomp: true).each do |line|
      if pending.empty?
        pending = +line
      else
        pending << " " << line.strip
      end
      depth += line.count("(") - line.count(")")
      next unless depth <= 0

      joined << pending
      pending = +""
      depth = 0
    end
    joined << pending unless pending.empty?
    joined
  end

  # `(type, name, default)` for each parameter; `void` yields none.
  #
  # The C++ default is kept rather than dropped: dui leans on it heavily
  # (`SetExpand(bool, bool bTriggerEvent = false)`), and without it every Ruby call
  # would have to spell out arguments the header already supplies.
  def self.split_parameters(text)
    return [] if text.strip.empty? || text.strip == "void"

    params = []
    split_top_level(text).each do |part|
      default = nil
      if part.include?("=")
        part, _separator, default = part.partition("=")
        default = default.strip
      end
      part = part.strip
      next if part.empty?

      # Split off the trailing identifier as the name, keeping any * or & with the
      # type: matching the separator as `[\s*&]+` would swallow the star, turning
      # `const uint8_t* pData` into a parameter of type uint8_t.
      match = part.match(/\A(.*?)(\w+)\z/m)
      if match && !match[1].strip.empty?
        params << [match[1].strip, match[2], default]
      else
        params << [part, "", default]
      end
    end
    params
  end

  # Public methods per class, with overloads kept in source order.
  #
  # `headers` should be the reachable set from reachable_headers; without it, every
  # file under include_root is read, including the platform variants dui did not
  # compile -- which is how ui::RichEdit briefly came to have methods belonging to the
  # Windows implementation.
  def self.read_method_declarations(include_root, headers = nil, defined = nil)
    methods = {}

    list = headers || Set.new(Dir.glob(File.join(include_root, "**", "*.h")))
    list.sort.each do |header|
      raw = stripped_source(header)
      # Declarations behind a platform guard the build did not take are not members of
      # the compiled class, and binding one produces a module that fails to load
      # rather than to link.
      raw = apply_platform_guards(raw, defined) unless defined.nil?

      raw.to_enum(:scan, CLASS_KEYWORD_WITH_KIND_RE).each do
        class_match = Regexp.last_match
        kind, class_name = class_match[1], class_match[2]
        body = class_body(raw, class_match.end(0) - 1)
        access = kind == "class" ? "private" : "public"

        join_continued_declarations(body).each do |line|
          stripped = line.strip
          if ["public:", "private:", "protected:"].include?(stripped)
            access = stripped[0...-1]
            next
          end
          next unless access == "public"

          decl = METHOD_DECL_RE.match(line)
          next if decl.nil?

          name = decl[:name]
          # Constructors and destructors: the binding supplies those.
          next if name == class_name || name.start_with?("~")

          returns = decl[:ret].strip.sub(/\A(?:virtual|inline|explicit)\s+/, "")
          (methods[class_name] ||= []) << MethodDecl.new(
            name,
            returns,
            split_parameters(decl[:params]),
            !decl[:const].nil?,
            !decl[:static].nil?
          )
        end
      end
    end
    methods
  end

  # The comment-stripped text of a header, cached for one generator run.
  #
  # Generating all six platform directories reads the same headers six times; comment
  # stripping is the expensive part of every parser, so it is done once per file.
  def self.stripped_source(path)
    @stripped_cache ||= {}
    @stripped_cache[path] ||= strip_comments(File.read(path, encoding: "UTF-8"))
  end

  # Blank out comments so their braces and semicolons cannot confuse the parsers.
  def self.strip_comments(text)
    out = text.chars
    index = 0
    while index < text.length
      if text[index] == "/" && index + 1 < text.length
        following = text[index + 1]
        if following == "/"
          ending = text.index("\n", index) || text.length
        elsif following == "*"
          found = text.index("*/", index + 2)
          ending = found.nil? ? text.length : found + 2
        else
          index += 1
          next
        end
        (index...ending).each do |position|
          out[position] = " " unless out[position] == "\n"
        end
        index = ending
        next
      end
      index += 1
    end
    out.join
  end

  # Blank the interior of every class body, keeping the declarations themselves.
  #
  # Only namespace-scope declarations matter here. dui's CRTP classes each carry a
  # member `typedef LabelTemplate<HBox> BaseClass;` naming their own base, and those
  # would otherwise compete with the real public aliases: scanned first in file order,
  # `BaseClass` wins the name, and every HBox-derived label silently resolves to
  # something called BaseClass.
  #
  # Class bodies specifically, not "anything inside braces" -- every declaration in
  # dui sits inside `namespace ui { ... }`, so blanking by brace depth would erase the
  # entire file.
  def self.blank_class_bodies(text)
    out = text.chars
    text.to_enum(:scan, CLASS_KEYWORD_RE).each do
      match = Regexp.last_match
      open_brace = match.end(0) - 1 # the regex consumes the opening brace
      depth = 0
      index = open_brace
      while index < text.length
        char = text[index]
        if char == "{"
          depth += 1
        elsif char == "}"
          depth -= 1
          if depth.zero?
            ((open_brace + 1)...index).each do |position|
              out[position] = " " unless out[position] == "\n"
            end
            break
          end
        end
        index += 1
      end
    end
    out.join
  end

  # Build the inheritance graph from dui's public headers.
  def self.read_hierarchy(include_root)
    typedefs = {}
    bases = {}
    templates = {}
    instantiations = {}

    Dir.glob(File.join(include_root, "**", "*.h")).sort.each do |header|
      text = blank_class_bodies(stripped_source(header))

      text.scan(TYPEDEF_RE).each do |template_name, arguments, name|
        ref = TypeRef.new(template_name, split_top_level(arguments))
        typedefs[name] = ref
        instantiations[ref.key] = name unless instantiations.key?(ref.key)
      end

      text.to_enum(:scan, CLASS_KEYWORD_RE).each do
        match = Regexp.last_match
        name = match[1]
        clause = match[2] || ""
        parsed = parse_base_clause(clause)
        parameters = template_parameters_before(text, match.begin(0))
        if parameters.nil?
          bases[name] = parsed
        else
          # Symbolic: these bases mention the template's own parameters and are only
          # meaningful once an instantiation supplies arguments.
          templates[name] = [parameters, parsed]
        end
      end
    end

    Hierarchy.new(
      typedefs: typedefs,
      bases: bases,
      templates: templates,
      instantiations: instantiations
    )
  end
end
