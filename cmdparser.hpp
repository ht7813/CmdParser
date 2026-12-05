// CLI Command Parser
// by ht7813
//
// SPDX-License-Identifier: MIT
#pragma once

#include <any>
#include <cstdio>
#include <stdexcept>
#include <typeinfo>
#include <typeindex>
#include <type_traits>
#include <utility>
#include <vector>
#include <string>
#include <unordered_map>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <algorithm>
#include <sstream>
#include <cctype>
#include <cmath>

// For demangle
#if defined(__GNUG__) || (defined(__clang__) && defined(__has_include))
#  if defined(__has_include)
#    if __has_include(<cxxabi.h>)
#      include <cxxabi.h>
#      define __CMDPARSER_HAS_CXA_DEMANGLE 1
#    endif
#  else
#    include <cxxabi.h>
#    define __CMDPARSER_HAS_CXA_DEMANGLE 1
#  endif
#endif

// ============================================================================
// C++ Standard Detection
// ============================================================================

#if defined(_MSVC_LANG)
    #define __CMDPARSER_CPP_STANDARD _MSVC_LANG // Why Microsoft make special on everything ?!?!
#else
    #define __CMDPARSER_CPP_STANDARD __cplusplus
#endif

#if __CMDPARSER_CPP_STANDARD < 201703L
    #error "cmdparser.hpp requires C++17 or later (std::any)"
#endif

// ============================================================================
// Debug Macros
// ============================================================================

#ifdef CMDPARSER_DEBUG
    #define CMDPARSER_DEBUG_PRINT(fmt, ...) \
        printf("[DEBUG] %s:%d: " fmt, __FILE__, __LINE__, ##__VA_ARGS__)
#else
    #define CMDPARSER_DEBUG_PRINT(fmt, ...) ((void)0)
#endif

namespace cmdparser {

// 前置声明
class CommandArgument;
class Command;
class CommandRegister;
class CommandParser;

// ============================================================================
// Internal Helpers
// ============================================================================
namespace __internal {
    inline bool endsWith(const std::string& str, const std::string& suffix) {
        #if __CMDPARSER_CPP_STANDARD >= 202002L
        return str.ends_with(suffix); // C++ 20
        #else
        if (suffix.size() > str.size()) return false;
        return str.rfind(suffix) == str.size() - suffix.size();
        #endif
    }

    inline bool isVariadicArg(const std::string& name) {
        return endsWith(name, "...");
    }
}

// ============================================================================
// 异常定义
// ============================================================================
namespace exceptions {

class InvalidCommandSyntax : public std::exception {
private:
    std::string message_;
public:
    explicit InvalidCommandSyntax(const std::string& msg) : message_(msg) {}
    explicit InvalidCommandSyntax(const char* msg) : message_(msg) {}
    const char* what() const noexcept override {
        return message_.c_str();
    }
};

class MissingRequiredArgument : public InvalidCommandSyntax {
public:
    explicit MissingRequiredArgument(const std::string& argName)
        : InvalidCommandSyntax("Missing required argument: " + argName) {}
};

class UnknownCommand : public InvalidCommandSyntax {
public:
    explicit UnknownCommand(const std::string& cmdName)
        : InvalidCommandSyntax("Unknown command: " + cmdName) {}
};

class DuplicateCommand : public InvalidCommandSyntax {
public:
    explicit DuplicateCommand(const std::string& cmdName)
        : InvalidCommandSyntax("Duplicate command: " + cmdName) {}
};

class DuplicateArgument : public InvalidCommandSyntax {
public:
    explicit DuplicateArgument(const std::string& cmdName)
        : InvalidCommandSyntax("Duplicate argument: " + cmdName) {}
};

class DuplicateArgumentAlias : public InvalidCommandSyntax {
public:
    explicit DuplicateArgumentAlias(const std::string& aliasName, const std::string& argName)
        : InvalidCommandSyntax("Duplicate alias " + aliasName + " for argument " + argName) {}
};

class ArgumentTypeMismatch : public InvalidCommandSyntax {
public:
    explicit ArgumentTypeMismatch(const std::string& argName)
        : InvalidCommandSyntax("Argument type mismatch: " + argName) {}
};

class ArgumentNotFound : public InvalidCommandSyntax {
public:
    explicit ArgumentNotFound(const std::string& argName)
        : InvalidCommandSyntax("Argument not found: " + argName) {}
};

} // namespace exceptions

// ============================================================================
// 类型转换辅助
// ============================================================================
namespace type_conversion {

template<typename T>
T parseValue(const std::string& str) {
    std::stringstream ss(str);
    T value;
    ss >> value;
    if (ss.fail() || !ss.eof()) {
        throw exceptions::InvalidCommandSyntax("Failed to convert '" + str + "' to requested type");
    }
    if constexpr (std::is_floating_point_v<T>) {
        if (std::isnan(value) || std::isinf(value)) {
            throw exceptions::InvalidCommandSyntax("Invalid floating point value: '" + str + "'");
        }
    }
    return value;
}

// 获取类型对应的默认值（用于解析失败时的回退）
template<typename T>
struct DefaultValue {
    static T get() { return T{}; }
};

template<>
struct DefaultValue<bool> {
    static bool get() { return false; }
};

template<>
struct DefaultValue<int> {
    static int get() { return 0; }
};

template<>
struct DefaultValue<long> {
    static long get() { return 0L; }
};

template<>
struct DefaultValue<float> {
    static float get() { return 0.0f; }
};

template<>
struct DefaultValue<double> {
    static double get() { return 0.0; }
};

template<>
struct DefaultValue<std::string> {
    static std::string get() { return ""; }
};

} // namespace type_conversion

// ============================================================================
// 类型擦除的值存储（基于 std::any，支持任意类型参数）
// ============================================================================
namespace detail {
    template<typename T, typename = void>
    struct IsStreamable : std::false_type {};

    template<typename T>
    struct IsStreamable<T, std::void_t<decltype(
        std::declval<std::ostream&>() << std::declval<const T&>())>> : std::true_type {};

    template<typename T>
    inline constexpr bool is_streamable_v = IsStreamable<T>::value;
} // namespace detail

class ArgumentValue {
private:
    using StringifyFunc = std::function<std::string(const std::any&)>;

    struct Converter {
        std::function<std::any(const std::string&)> convert;
        StringifyFunc stringify;
    };

    std::type_index type_;           // 声明/目标类型（延迟转换时 any 可能为空）
    std::any data_;                  // std::any 负责生命周期与深拷贝
    StringifyFunc toString_;
    std::string rawString_;          // 延迟转换用的原始字符串
    bool isLazy_ = false;

    // 默认字符串化：string 原样返回，可流输出的类型用 operator<<，
    // 其余返回 "<type>"，这样不可流输出的自定义类型也不会编译失败
    template<typename T>
    static std::string defaultStringify(const T& value) {
        if constexpr (std::is_same_v<T, std::string>) {
            return value;
        } else if constexpr (detail::is_streamable_v<T>) {
            std::stringstream ss;
            ss << value;
            return ss.str();
        } else {
            return std::string("<") + typeid(T).name() + ">";
        }
    }

    template<typename T>
    static auto defaultStringifier() {
        return [](const T& value) { return defaultStringify<T>(value); };
    }

    // 把 any 中的值转成字符串；具体类型在构造期由模板捕获
    template<typename T>
    static std::string stringify(const std::any& data) {
        const T* p = std::any_cast<T>(&data);
        return p ? defaultStringify<T>(*p) : std::string();
    }

    // 字符串 -> std::any；内建类型走这里
    template<typename T>
    static std::any convertFromString(const std::string& str) {
        if constexpr (std::is_same_v<T, std::string>) {
            return std::any(str);   // 原样保留，避免 stringstream 按空白截断
        } else if constexpr (std::is_same_v<T, bool>) {
            std::string lower = str;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower == "true" || lower == "1" || lower == "yes" || lower == "on")  return std::any(true);
            if (lower == "false" || lower == "0" || lower == "no" || lower == "off") return std::any(false);
            throw exceptions::InvalidCommandSyntax("Failed to convert '" + str + "' to requested type");
        } else {
            return std::any(type_conversion::parseValue<T>(str));
        }
    }

    // 类型表项：把「解析」和「字符串化」打包成一对可调用对象
    template<typename T>
    static std::pair<std::type_index, Converter> converterItem() {
        return {std::type_index(typeid(T)), Converter{
            [](const std::string& s) -> std::any { return convertFromString<T>(s); },
            [](const std::any& a) -> std::string { return stringify<T>(a); }
        }};
    }

    static std::unordered_map<std::type_index, Converter> builtinConverters() {
        return {
            converterItem<int>(),
            converterItem<long>(),
            converterItem<long long>(),
            converterItem<unsigned int>(),
            converterItem<unsigned long>(),
            converterItem<unsigned long long>(),
            converterItem<float>(),
            converterItem<double>(),
            converterItem<long double>(),
            converterItem<size_t>(),
            converterItem<std::string>(),
            converterItem<bool>(),
        };
    }

    // 全局注册表：内建类型 + 用户通过 registerConverter 注册的类型
    static std::unordered_map<std::type_index, Converter>& converterRegistry() {
        static std::unordered_map<std::type_index, Converter> registry = builtinConverters();
        return registry;
    }

    static std::mutex& converterMutex() {
        static std::mutex mutex;
        return mutex;
    }

    // 返回副本，避免调用用户回调时仍持有锁
    static std::optional<Converter> findConverter(const std::type_index& type) {
        std::lock_guard<std::mutex> lock(converterMutex());
        auto& registry = converterRegistry();
        auto it = registry.find(type);
        if (it == registry.end()) return std::nullopt;
        return it->second;
    }

    template<typename T, typename ParseFn, typename StringifyFn>
    static void registerConverterImpl(ParseFn parse, StringifyFn stringify) {
        using D = std::decay_t<T>;
        static_assert(std::is_copy_constructible_v<D>,
                      "Registered types must be copy-constructible (stored in std::any)");

        Converter converter;
        converter.convert = [parser = std::move(parse)](const std::string& s) -> std::any {
            return std::any(static_cast<D>(parser(s)));
        };
        converter.stringify = [toStr = std::move(stringify)](const std::any& a) -> std::string {
            const D* p = std::any_cast<D>(&a);
            return p ? toStr(*p) : std::string();
        };

        std::lock_guard<std::mutex> lock(converterMutex());
        converterRegistry()[std::type_index(typeid(D))] = std::move(converter);
    }

    void clear() {
        data_.reset();
        type_ = std::type_index(typeid(void));
        toString_ = nullptr;
        rawString_.clear();
        isLazy_ = false;
    }

public:
    // ------------------------------------------------------------------------
    // 自定义类型转换器注册
    // ------------------------------------------------------------------------
    // parse:     T(const std::string&)  —— 把命令行字符串解析成 T
    // stringify: std::string(const T&) —— 可选，默认用 operator<<（不可流输出时为 "<type>"）
    //
    // 注册全局生效，应在任何 parse() 之前完成；可以覆盖内建类型。
    // 注销内建类型会让该类型无法再从字符串解析，请谨慎使用。
    template<typename T, typename ParseFn>
    static void registerConverter(ParseFn parse) {
        registerConverterImpl<T>(std::move(parse), defaultStringifier<std::decay_t<T>>());
    }

    template<typename T, typename ParseFn, typename StringifyFn>
    static void registerConverter(ParseFn parse, StringifyFn stringify) {
        registerConverterImpl<T>(std::move(parse), std::move(stringify));
    }

    template<typename T>
    static bool unregisterConverter() {
        std::lock_guard<std::mutex> lock(converterMutex());
        return converterRegistry().erase(std::type_index(typeid(std::decay_t<T>))) != 0;
    }

    template<typename T>
    static bool hasConverter() {
        return findConverter(std::type_index(typeid(std::decay_t<T>))).has_value();
    }

    // 用已注册的 stringify（或 operator<<）把值转为字符串，供 defaultValue 使用
    template<typename T>
    static std::string toStringOf(const T& value) {
        using D = std::decay_t<T>;
        if (auto converter = findConverter(std::type_index(typeid(D)))) {
            return converter->stringify(std::any(value));
        }
        return defaultStringify<T>(value);  // 用原始 T，兼容字符串字面量数组
    }

    // ------------------------------------------------------------------------
    // 构造 / 拷贝 / 移动
    // ------------------------------------------------------------------------
    ArgumentValue() : type_(typeid(void)) {}

    // 任意可拷贝、可流输出的类型，直接交给 std::any 保存
    template<typename T,
             std::enable_if_t<
                 !std::is_same_v<std::decay_t<T>, ArgumentValue> &&
                 !std::is_same_v<std::decay_t<T>, const char*> &&
                 !std::is_same_v<std::decay_t<T>, char*>, int> = 0>
    explicit ArgumentValue(const T& value)
        : type_(typeid(std::decay_t<T>))
        , data_(value)
        , isLazy_(false) {
        // 若该类型注册了自定义 stringify，toString()/dump() 也一并生效
        if (auto converter = findConverter(type_)) {
            toString_ = converter->stringify;
        } else {
            toString_ = &stringify<std::decay_t<T>>;
        }
    }

    // 字符串字面量 / char* 统一按 std::string 保存
    explicit ArgumentValue(const char* str) : ArgumentValue(std::string(str)) {}
    explicit ArgumentValue(char* str) : ArgumentValue(std::string(str)) {}

    // 字符串构造（延迟转换，默认保存为 string）
    explicit ArgumentValue(const std::string& str)
        : type_(typeid(std::string))
        , data_(str)
        , toString_(&stringify<std::string>)
        , rawString_(str)
        , isLazy_(true) {}

    // 从字符串构造并指定目标类型
    ArgumentValue(const std::string& str, const std::type_index& targetType)
        : type_(targetType)
        , rawString_(str)
        , isLazy_(true) {
        convertLazy();
    }

    ~ArgumentValue() = default;

    // std::any 自带深拷贝，无需再手写（旧实现的拷贝构造会直接抛异常）
    ArgumentValue(const ArgumentValue&) = default;
    ArgumentValue& operator=(const ArgumentValue&) = default;

    // 移动后显式清空源对象，保证 isEmpty() 行为跨标准库实现一致
    ArgumentValue(ArgumentValue&& other) noexcept
        : type_(other.type_)
        , data_(std::move(other.data_))
        , toString_(std::move(other.toString_))
        , rawString_(std::move(other.rawString_))
        , isLazy_(other.isLazy_) {
        other.clear();
    }

    ArgumentValue& operator=(ArgumentValue&& other) noexcept {
        if (this != &other) {
            data_ = std::move(other.data_);
            type_ = other.type_;
            toString_ = std::move(other.toString_);
            rawString_ = std::move(other.rawString_);
            isLazy_ = other.isLazy_;
            other.clear();
        }
        return *this;
    }

    void convertLazy() {
        if (!isLazy_) return;
        // 已转换过的非 string 值，跳过
        if (data_.has_value() && type_ != std::type_index(typeid(std::string))) return;

        auto converter = findConverter(type_);
        if (!converter) {
            // 未注册该类型：保持延迟状态，访问时由 as<T>() 报类型错误
            return;
        }
        data_ = converter->convert(rawString_);   // std::any 自动释放旧值
        toString_ = converter->stringify;
        isLazy_ = false;
    }

    template<typename T>
    const T& as() const {
        if (isLazy_) {
            const_cast<ArgumentValue*>(this)->convertLazy();
        }
        if (type_ != std::type_index(typeid(T))) {
            throw exceptions::ArgumentTypeMismatch("Cannot cast argument to requested type");
        }
        const T* p = std::any_cast<T>(&data_);
        if (!p) {
            throw exceptions::ArgumentTypeMismatch("Cannot cast argument to requested type");
        }
        return *p;
    }

    std::string toString() const {
        if (isLazy_) return rawString_;
        if (toString_ && data_.has_value()) return toString_(data_);
        return "";
    }

    std::type_index type() const { return type_; }
    bool isEmpty() const { return !data_.has_value(); }
    bool isLazy() const { return isLazy_; }

    void setTargetType(const std::type_info& type) {
        std::type_index target(type);
        if (isLazy_ && type_ != target) {
            type_ = target;
            data_.reset();
            toString_ = nullptr;
            convertLazy();
        }
    }
};

// ============================================================================
// 自定义类型转换器 —— 便捷入口
// ============================================================================
// cmdparser::registerConverter<T>(parse) / (parse, stringify)
// 也可直接调用 ArgumentValue::registerConverter<T>(...)。
template<typename T, typename ParseFn>
inline void registerConverter(ParseFn&& parse) {
    ArgumentValue::registerConverter<T>(std::forward<ParseFn>(parse));
}

template<typename T, typename ParseFn, typename StringifyFn>
inline void registerConverter(ParseFn&& parse, StringifyFn&& stringify) {
    ArgumentValue::registerConverter<T>(std::forward<ParseFn>(parse),
                                        std::forward<StringifyFn>(stringify));
}

template<typename T>
inline bool unregisterConverter() { return ArgumentValue::unregisterConverter<T>(); }

template<typename T>
inline bool hasConverter() { return ArgumentValue::hasConverter<T>(); }

// ============================================================================
// CommandArgument - 解析后的参数集合
// ============================================================================
class CommandArgument {
private:
    std::unordered_map<std::string, ArgumentValue> args_;
    std::vector<ArgumentValue> positionalArgs_; // 位置参数

public:
    CommandArgument() = default;

    // std::any 让 ArgumentValue 可拷贝，下面两个重载都能正常工作
    void set(const std::string& name, const ArgumentValue& value) {
        args_.insert_or_assign(name, value);
    }

    // 移动版本
    void set(const std::string& name, ArgumentValue&& value) {
        args_.insert_or_assign(name, std::move(value));
    }

    template<typename T>
    void set(const std::string& name, const T& value) {
        args_.insert_or_assign(name, ArgumentValue(value));
    }

    void set(const std::string& name, const std::string& value) {
        args_.insert_or_assign(name, ArgumentValue(value));
    }


    void addPositional(ArgumentValue&& value) {
        positionalArgs_.push_back(std::move(value));
    }

    // 获取命名参数
    template<typename T>
    const T& get(const std::string& name) const {
        auto it = args_.find(name);
        if (it == args_.end()) {
            throw exceptions::ArgumentNotFound(name);
        }
        return it->second.as<T>();
    }

    // 获取位置参数
    template<typename T>
    const T& getPositional(size_t index) const {
        if (index >= positionalArgs_.size()) {
            throw exceptions::InvalidCommandSyntax("Positional argument index out of range");
        }
        return positionalArgs_[index].as<T>();
    }

    // 检查是否存在
    bool has(const std::string& name) const {
        return args_.find(name) != args_.end();
    }

    size_t positionalCount() const { return positionalArgs_.size(); }

    // 获取所有参数名
    std::vector<std::string> getArgumentNames() const {
        std::vector<std::string> names;
        for (const auto& pair : args_) {
            names.push_back(pair.first);
        }
        return names;
    }

    // 获取参数类型名
    std::string getTypeName(const std::string& name) const {
        auto it = args_.find(name);
        if (it == args_.end()) {
            return "unknown";
        }
        return it->second.type().name();
    }

    // 调试输出
    void dump() const {
        printf("Arguments:\n");
        for (const auto& pair : args_) {
            printf("  %s = %s (type: %s)\n", 
                   pair.first.c_str(), 
                   pair.second.toString().c_str(),
                   pair.second.type().name());
        }
        printf("Positional:\n");
        for (size_t i = 0; i < positionalArgs_.size(); i++) {
            printf("  [%zu] = %s\n", i, positionalArgs_[i].toString().c_str());
        }
    }
};

// ============================================================================
// Command - 命令定义（内部存储）
// ============================================================================
class Command {
public:
    struct ArgumentDef {
        std::string name;
        std::type_index type;
        bool isPositional;
        bool isOptional;
        bool hasDefault;
        std::string defaultValue;
        std::string description;
        std::vector<std::string> aliases; // 可选：短选项别名

        ArgumentDef()
        : name("")
        , type(typeid(void))
        , isPositional(false)
        , isOptional(true), hasDefault(false) {}

        ArgumentDef(const std::string& n, const std::type_info& t, bool pos = false, bool opt = true)
            : name(n), type(t), isPositional(pos), isOptional(opt), hasDefault(false) {}
        
        void addAlias(const std::string& alias) {
            if (std::find(aliases.begin(), aliases.end(), alias) != aliases.end()) throw exceptions::DuplicateArgumentAlias(alias, name);
            aliases.push_back(alias);
        }
        void setDefault(const std::string& value) {
            defaultValue = value;
            hasDefault = true;
        }
        void setDescription(const std::string& value) {
            description = value;
        }
    };

private:
    std::string name_;
    std::string description_;
    std::vector<ArgumentDef> argDefs_;
    std::unordered_map<std::string, size_t> argIndex_; // 名称 -> 索引
    std::function<bool(CommandArgument&)> handler_;
    bool hasHandler_ = false;

public:
    Command(const std::string& name) : name_(name) {}

    void setDescription(const std::string& desc) { description_ = desc; }

    void addArgument(const std::string& name, const std::type_info& type, bool positional = false, bool optional = true) {
        if (argIndex_.find(name) != argIndex_.end()) {
            throw exceptions::DuplicateArgument(name);
        }
        
        // 2. 检查是否和其他参数的别名冲突
        for (const auto& existing : argDefs_) {
            for (const auto& alias : existing.aliases) {
                if (alias == name) {
                    throw exceptions::DuplicateArgument(
                        "Argument name '" + name + "' conflicts with alias of '" + 
                        existing.name + "'"
                    );
                }
            }
            if ((existing.isPositional && existing.isOptional) && (positional && !optional))
                throw exceptions::InvalidCommandSyntax("Required positional arguments cannot appear after optional positional arguments");
            if ((existing.isPositional && __internal::isVariadicArg(existing.name)) && positional)
                throw exceptions::InvalidCommandSyntax("New positional arguments cannot appear after long positional arguments (ends with ...)");
        }
        argIndex_[name] = argDefs_.size();
        argDefs_.emplace_back(name, type, positional, optional);
    }

    void setHandler(std::function<bool(CommandArgument&)> handler) {
        handler_ = handler;
        hasHandler_ = true;
    }

    const std::string& getName() const { return name_; }
    const std::string& getDescription() const { return description_; }
    std::vector<ArgumentDef>& getArguments2() { return argDefs_; }
    const std::vector<ArgumentDef>& getArguments() const { return argDefs_; }

    bool hasHandler() const { return hasHandler_; }

    // 执行命令
    bool execute(CommandArgument& args) const {
        if (!hasHandler_) {
            throw exceptions::InvalidCommandSyntax("Command has no handler: " + name_);
        }
        return handler_(args);
    }

    // 参数验证
    void validateArgs(const CommandArgument& args) const {
        size_t positionalIndex = 0;
        
        for (const auto& def : argDefs_) {
            if (def.isPositional) {
                // 位置参数：检查 positionalArgs_ 是否提供了该位置的值
                if (!def.isOptional && positionalIndex >= args.positionalCount()) {
                    throw exceptions::MissingRequiredArgument(def.name);
                }
                positionalIndex++;
            } else {
                // 命名参数：检查 args_ 中是否存在
                if (!def.isOptional && !args.has(def.name)) {
                    throw exceptions::MissingRequiredArgument(def.name);
                }
            }
        }
    }
};

// ============================================================================
// CommandRegister - 命令注册器
// ============================================================================
class CommandRegister {
private:
    std::shared_ptr<Command> cmd_;
    [[maybe_unused]] CommandParser* parser_;
    size_t currentArgIndex_ = 0;

public:
    CommandRegister(std::shared_ptr<Command> cmd, CommandParser* parser = nullptr)
        : cmd_(cmd), parser_(parser) {}

    // 注册参数（位置固定）
    template<typename T>
    CommandRegister& argument(const std::string& name) {
        static_assert(!std::is_same_v<T, bool>, 
                  "bool arguments must be declared using .flag()");
        cmd_->addArgument(name, typeid(T), false, false); // 必填
        currentArgIndex_ = cmd_->getArguments().size() - 1;
        return *this;
    }

    // 注册参数（位置固定，可选）
    template<typename T>
    CommandRegister& argumentOptional(const std::string& name) {
        static_assert(!std::is_same_v<T, bool>, 
                  "bool arguments must be declared using .flag()");
        cmd_->addArgument(name, typeid(T), false, true);
        currentArgIndex_ = cmd_->getArguments().size() - 1;
        return *this;
    }

    // 注册任意位置参数（带标志，如 --message, -i, -o）
    CommandRegister& flag(const std::string& name) {
        cmd_->addArgument(name, typeid(bool), false, true);
        currentArgIndex_ = cmd_->getArguments().size() - 1;
        return *this;
    }

    // 注册位置参数（按顺序）
    template<typename T>
    CommandRegister& positional(const std::string& name) {
        static_assert(!std::is_same_v<T, bool>, 
                  "bool positionals are not supported, use .flag()");
        cmd_->addArgument(name, typeid(T), true, false); // 必填位置参数
        currentArgIndex_ = cmd_->getArguments().size() - 1;
        return *this;
    }

    // 注册位置参数（可选）
    template<typename T>
    CommandRegister& positionalOptional(const std::string& name) {
        static_assert(!std::is_same_v<T, bool>, 
                  "bool positionals are not supported, use .flag()");
        cmd_->addArgument(name, typeid(T), true, true);
        currentArgIndex_ = cmd_->getArguments().size() - 1;
        return *this;
    }

    // 设置执行函数
    CommandRegister& execute(std::function<bool(CommandArgument&)> handler) {
        cmd_->setHandler(handler);
        return *this;
    }

    CommandRegister& alias(const std::string& aliasName) {
        auto& argDefs = cmd_->getArguments2();
        if (currentArgIndex_ >= argDefs.size()) {
            throw exceptions::InvalidCommandSyntax("No argument to add alias to");
        }
        for (const auto& def : argDefs) {
            if (def.name == aliasName) {
                throw exceptions::DuplicateArgument(
                    "Alias name '" + aliasName + "' conflicts with a existing argument"
                );
            }
            if (std::find(def.aliases.begin(), def.aliases.end(), aliasName) != def.aliases.end()) {
                throw exceptions::DuplicateArgumentAlias(
                    aliasName, def.name
                );
            }
        }
        argDefs[currentArgIndex_].addAlias(aliasName);
        return *this;
    }

    CommandRegister& argDescription(const std::string& description) {
        auto& argDefs = cmd_->getArguments2();
        if (currentArgIndex_ >= argDefs.size()) {
            throw exceptions::InvalidCommandSyntax("No argument to set description to");
        }
        argDefs[currentArgIndex_].setDescription(description);
        return *this;
    }

    template<typename T>
    CommandRegister& defaultValue(const T& value) {
        if (currentArgIndex_ >= cmd_->getArguments().size()) {
            throw exceptions::InvalidCommandSyntax(
                "No argument to set default value for"
            );
        }
        
        auto& argDef = cmd_->getArguments2()[currentArgIndex_];
        
        // 类型检查（编译时）
        static_assert(!std::is_same_v<T, bool>, 
                      "Boolean arguments should use .flag()");

        if (!(argDef.isOptional && !argDef.isPositional)) {
            throw exceptions::InvalidCommandSyntax(
                "Only .argumentOptional args can have default values"
            );
        }
        
        // 存储默认值：优先用已注册类型的 stringify，
        // 这样 defaultValue(Point{...}) 能被对应的 parse 正确还原
        argDef.setDefault(ArgumentValue::toStringOf(value));
        
        return *this;
    }

    // 设置描述
    CommandRegister& description(const std::string& desc) {
        cmd_->setDescription(desc);
        return *this;
    }

    std::shared_ptr<Command> getCommand() const { return cmd_; }
};

// ============================================================================
// CommandParser - 核心解析器
// ============================================================================
class CommandParser {
private:
    std::unordered_map<std::string, std::shared_ptr<Command>> commands_;
    std::unordered_map<std::string, std::string> aliasToCommand_;
    std::string programName_;
    bool caseSensitive_ = true;

    // 内部解析函数
    std::pair<std::string, CommandArgument> parseTokens(const std::vector<std::string>& tokens) const {
        if (tokens.empty()) {
            throw exceptions::InvalidCommandSyntax("Empty command");
        }

        std::string cmdName = tokens[0];
        if (!caseSensitive_) { // 不区分大小写
            // 转小写
            std::transform(cmdName.begin(), cmdName.end(), cmdName.begin(), ::tolower);
        }

        // 查找命令
        auto it = commands_.find(cmdName);
        if (it == commands_.end()) {
            // 尝试别名
            auto aliasIt = aliasToCommand_.find(cmdName);
            if (aliasIt != aliasToCommand_.end()) {
                cmdName = aliasIt->second;
                it = commands_.find(cmdName);
            }
        }

        if (it == commands_.end()) {
            throw exceptions::UnknownCommand(tokens[0]);
        }

        const auto& cmd = it->second;
        CommandArgument args;

        // 解析参数
        std::string currentArgName;
        bool expectValue = false;
        bool stopParsing = false;
        std::vector<std::string> queuePositionals;

        auto findArgDef = [&](const std::string& name) -> const Command::ArgumentDef* {
            CMDPARSER_DEBUG_PRINT("Finding Argument: %s\n", name.c_str());
            for (const auto& argDef : cmd->getArguments()) {
                if (argDef.name == name ||
                    std::find(argDef.aliases.begin(), argDef.aliases.end(), name) != argDef.aliases.end()) {
                    return &argDef;
                }
            }
            return nullptr;
        };

        for (size_t i = 1; i < tokens.size(); i++) {
            const std::string& token = tokens[i];
            if (stopParsing) {
                CMDPARSER_DEBUG_PRINT("Pushing Token to positional queue: %s\n", token.c_str());
                queuePositionals.push_back(token);
                continue;
            } else if (token == "--") {
                stopParsing = true;
                continue;
            }
            CMDPARSER_DEBUG_PRINT("Processing Token: %s\n", token.c_str());

            if (expectValue) {
                if (token.empty()) {
                    throw exceptions::InvalidCommandSyntax("Empty value for argument: " + currentArgName);
                }

                const auto* argDef = findArgDef(currentArgName);
                if (argDef) {
                    args.set(currentArgName, ArgumentValue(token, argDef->type));
                } else {
                    args.set(currentArgName, ArgumentValue(token));
                }

                expectValue = false;
                currentArgName.clear();
                continue;
            }

            // 检查是否是标志参数（以 - 或 -- 开头）
            if (token.size() > 1 && (token[0] == '-' || token[0] == '/')) {
                const auto* argDef = findArgDef(token);

                if (argDef != nullptr) {
                    if (argDef->type == typeid(bool)) {
                        args.set(argDef->name, true);
                    } else if (i + 1 < tokens.size() && !tokens[i + 1].empty()) {
                        args.set(argDef->name, ArgumentValue(tokens[i + 1], argDef->type));
                        i++; // 跳过值
                    } else if (!argDef->isOptional) {
                        throw exceptions::MissingRequiredArgument(argDef->name);
                    }
                } else if (token[0] == '-' && token.size() > 2 && token[1] != '-') {
                    // 短选项展开：-abc 变成 -a -b -c，但如果某个短选项需要值，
                    // 则优先把后缀内容当成该选项的值（如 -uamy）
                    bool handled = false;
                    for (size_t j = 1; j < token.size(); j++) {
                        std::string flagName = std::string("-") + token[j];
                        CMDPARSER_DEBUG_PRINT("Expanded Flag: %s\n", flagName.c_str());
                        const auto* shortArgDef = findArgDef(flagName);
                        if (shortArgDef == nullptr) {
                            CMDPARSER_DEBUG_PRINT("Unknown Flag: %s\n", flagName.c_str());
                            CMDPARSER_DEBUG_PRINT("Pushing Token to positional queue: %s\n", token.c_str());
                            queuePositionals.push_back(token);
                            handled = true;
                            break;
                        }

                        if (shortArgDef->type == typeid(bool)) {
                            args.set(shortArgDef->name, true);
                            continue;
                        }

                        if (j + 1 < token.size()) {
                            const std::string value = token.substr(j + 1);
                            args.set(shortArgDef->name, ArgumentValue(value, shortArgDef->type));
                            handled = true;
                            break;
                        }

                        if (i + 1 < tokens.size() && !tokens[i + 1].empty()) {
                            // 与 -uVALUE 分支保持一致：按声明类型转换
                            args.set(shortArgDef->name, ArgumentValue(tokens[i + 1], shortArgDef->type));
                            i++;
                        } else if (!shortArgDef->isOptional) {
                            throw exceptions::MissingRequiredArgument(shortArgDef->name);
                        }
                        handled = true;
                        break;
                    }
                    if (!handled) {
                        handled = true;
                    }
                    if (!handled) {
                        CMDPARSER_DEBUG_PRINT("Pushing Token to positional queue: %s\n", token.c_str());
                        queuePositionals.push_back(token);
                    }
                } else {
                    // 未知标志，作为位置参数
                    CMDPARSER_DEBUG_PRINT("Pushing Token to positional queue: %s\n", token.c_str());
                    queuePositionals.push_back(token);
                }
            } else {
                // 位置参数
                CMDPARSER_DEBUG_PRINT("Pushing Token to positional queue: %s\n", token.c_str());
                queuePositionals.push_back(token);
            }
        }
        // ============================================================================
        // Add Positionals + Fill Defaults
        // ============================================================================

        size_t positionalIndex = 0;
        bool hasVariadic = false;
        size_t variadicIdx = (size_t)-1;

        // 1. 查找变长参数
        for (size_t i = 0; i < cmd->getArguments().size(); i++) {
            const auto& def = cmd->getArguments()[i];
            if (def.isPositional && __internal::isVariadicArg(def.name)) {
                hasVariadic = true;
                variadicIdx = i;
                break;
            }
        }

        // 2. 分配位置参数
        for (size_t i = 0; i < cmd->getArguments().size(); i++) {
            const auto& def = cmd->getArguments()[i];
            
            if (!def.isPositional) {
                continue;  // 命名参数稍后处理
            }
            
            // 变长参数：吃掉所有剩余 token
            if (hasVariadic && i == variadicIdx) {
                while (positionalIndex < queuePositionals.size()) {
                    args.addPositional(ArgumentValue(
                        queuePositionals[positionalIndex++], 
                        def.type
                    ));
                }
                continue;
            }
            
            // 普通位置参数
            if (positionalIndex < queuePositionals.size()) {
                args.addPositional(ArgumentValue(
                    queuePositionals[positionalIndex++], 
                    def.type
                ));
            } else if (!def.isOptional) {
                throw exceptions::MissingRequiredArgument(def.name);
            }
        }

        // 3. 检查多余的 token（没有变长参数时）
        if (!hasVariadic && positionalIndex < queuePositionals.size()) {
            CMDPARSER_DEBUG_PRINT("positionalIndex: %zu, queuePositionals size: %zu\n", positionalIndex, queuePositionals.size());
            std::string rawData;
            for (const auto& data : queuePositionals) {
                rawData += data;
                rawData += ",";
            }
            CMDPARSER_DEBUG_PRINT("Data: %s\n", rawData.c_str());
            throw exceptions::InvalidCommandSyntax(
                "Too many positional arguments"
            );
        }

        // 4. 填充默认值（对所有命名参数）
        for (const auto& def : cmd->getArguments()) {
            if (!def.isPositional && def.hasDefault && !args.has(def.name)) {
                args.set(def.name, ArgumentValue(def.defaultValue, def.type));
            }
        }
        // 验证必填参数
        cmd->validateArgs(args);

        return {cmdName, std::move(args)};
    }

    bool executeCommand(const std::string& name, CommandArgument& args) {
        auto it = commands_.find(name);
        if (it == commands_.end()) {
            throw exceptions::UnknownCommand(name);
        }
        const auto& cmd = it->second;
        return cmd->execute(args);
    }

public:
    CommandParser(const std::string& programName = "program") 
        : programName_(programName) {}

    // 注册命令（返回注册器）
    CommandRegister registerCommand(const std::string& name) {
        if (commands_.find(name) != commands_.end()) {
            throw exceptions::DuplicateCommand(name);
        }
        auto cmd = std::make_shared<Command>(name);
        commands_[name] = cmd;
        return CommandRegister(cmd, this);
    }

    // 注册别名
    void registerAlias(const std::string& alias, const std::string& command) {
        if (commands_.find(command) == commands_.end()) {
            throw exceptions::UnknownCommand(command);
        }
        aliasToCommand_[alias] = command;
    }

    // 解析命令行字符串
    bool parse(const std::string& cmdLine) {
        // 简单的分词（支持引号）
        std::vector<std::string> tokens;
        std::string current;
        bool inQuotes = false;
        char quoteChar = '"';

        for (char c : cmdLine) {
            if (inQuotes) {
                if (c == quoteChar) {
                    if (!current.empty()) tokens.push_back(current); // push token
                    current.clear(); // clear current
                    inQuotes = false; // 取消设置状态
                } else {
                    current += c; // 按原样处理
                }
            } else if (c == '"' || c == '\'') { // 是quote
                inQuotes = true;
                quoteChar = c;
            } else if (std::isspace(c)) { // 遇到空格
                if (!current.empty()) tokens.push_back(current); // push token
                current.clear(); // clear current
            } else {
                current += c;
            }
        }
        if (inQuotes) {
            throw exceptions::InvalidCommandSyntax("Unclosed Quote");
        }

        if (!current.empty()) {
            tokens.push_back(current);
        }

        if (tokens.empty()) {
            throw exceptions::InvalidCommandSyntax("Empty command line");
        }

        auto result = parseTokens(tokens);
        return executeCommand(result.first, result.second);
    }

    // 解析 argv/argc（标准main参数）
    bool parse(int argc, char* argv[]) {
        std::vector<std::string> tokens;
        // 跳过程序名（argv[0]）
        for (int i = 1; i < argc; i++) {
            tokens.push_back(argv[i]);
        }
        if (tokens.empty()) {
            throw exceptions::InvalidCommandSyntax("No command specified");
        }
        // 然后可以直接用（因为argv已经帮你切好了）
        auto result = parseTokens(tokens);
        return executeCommand(result.first, result.second);
    }

    // ============================================================================
    // Help Generation
    // ============================================================================

    std::string getHelp() const {
        std::stringstream ss;
        ss << "Usage: " << programName_ << " <command> [options]\n\n";
        ss << "Commands:\n";
        
        for (const auto& pair : commands_) {
            const auto& cmd = pair.second;
            ss << "  " << cmd->getName();
            
            if (!cmd->getDescription().empty()) {
                ss << "  - " << cmd->getDescription();
            }
            ss << "\n";
        }
        
        ss << "\n";
        ss << "Global Options:\n";
        ss << "  --help, -h  Show this help message\n";
        ss << "  --version   Show version information\n";
        ss << "\n";
        ss << "For more help on a specific command:\n";
        ss << "  " << programName_ << " help <command>\n";
        
        return ss.str();
    }

    std::string getHelp(const std::string& commandName) const {
        auto it = commands_.find(commandName);
        if (it == commands_.end()) {
            return "Unknown command: " + commandName;
        }
        
        const auto& cmd = it->second;
        std::stringstream ss;
        
        // 命令名称和描述
        ss << "Command: " << cmd->getName() << "\n";
        if (!cmd->getDescription().empty()) {
            ss << cmd->getDescription() << "\n";
        }
        ss << "\n";
        
        // 用法
        ss << "Usage: " << programName_ << " " << cmd->getName();
        
        // 添加命名参数
        bool hasNamedArgs = false;
        for (const auto& arg : cmd->getArguments()) {
            if (!arg.isPositional) {
                if (!hasNamedArgs) {
                    ss << " [options]";
                    hasNamedArgs = true;
                }
            }
        }
        
        // 添加位置参数
        for (const auto& arg : cmd->getArguments()) {
            if (arg.isPositional) {
                if (__internal::isVariadicArg(arg.name)) {
                    if (arg.isOptional) {
                        ss << " [" << arg.name << "]";
                    } else {
                        ss << " " << arg.name;
                    }
                } else {
                    if (arg.isOptional) {
                        ss << " [" << arg.name << "]";
                    } else {
                        ss << " " << arg.name;
                    }
                }
            }
        }
        ss << "\n\n";
        
        // 命名参数（选项）
        bool hasOptions = false;
        for (const auto& arg : cmd->getArguments()) {
            if (!arg.isPositional) {
                if (!hasOptions) {
                    ss << "Options:\n";
                    hasOptions = true;
                }
                
                // 选项名称（包括别名）
                std::string names = arg.name;
                for (const auto& alias : arg.aliases) {
                    names += ", " + alias;
                }
                ss << "  " << names;
                
                // 类型
                ss << " <" << demangle(arg.type.name()) << ">";
                
                // 是否必填
                if (arg.isOptional) {
                    ss << " (optional)";
                } else {
                    ss << " (required)";
                }
                
                // 默认值
                if (arg.isOptional && arg.hasDefault) {
                    ss << " [default: " << arg.defaultValue << "]";
                }
                
                // 描述
                if (!arg.description.empty()) {
                    ss << "\n      " << arg.description;
                }
                
                ss << "\n";
            }
        }
        
        if (hasOptions) ss << "\n";
        
        // 位置参数
        bool hasPositionals = false;
        for (const auto& arg : cmd->getArguments()) {
            if (arg.isPositional) {
                if (!hasPositionals) {
                    ss << "Arguments:\n";
                    hasPositionals = true;
                }
                
                ss << "  " << arg.name;
                
                // 变长参数标识
                if (__internal::isVariadicArg(arg.name)) {
                    ss << " (variadic)";
                    if (arg.isOptional) {
                        ss << " [0 or more]";
                    } else {
                        ss << " [1 or more]";
                    }
                } else {
                    if (arg.isOptional) {
                        ss << " (optional)";
                    } else {
                        ss << " (required)";
                    }
                }
                
                // 类型
                ss << " <" << demangle(arg.type.name()) << ">";
                
                // 默认值（只有可选且有默认值时）
                if (arg.isOptional && arg.hasDefault) {
                    ss << " [default: " << arg.defaultValue << "]";
                }
                
                // 描述
                if (!arg.description.empty()) {
                    ss << "\n      " << arg.description;
                }
                
                ss << "\n";
            }
        }
        
        if (hasPositionals) ss << "\n";
        
        // 执行器提示
        ss << "Examples:\n";
        ss << "  " << programName_ << " " << cmd->getName();
        
        // 找一个示例
        bool first = true;
        for (const auto& arg : cmd->getArguments()) {
            if (arg.isPositional) {
                if (__internal::isVariadicArg(arg.name)) {
                    if (arg.isOptional) {
                        ss << " [value...]";
                    } else {
                        ss << " value...";
                    }
                } else {
                    if (arg.isOptional) {
                        ss << " [" << arg.name << "]";
                    } else {
                        ss << " " << arg.name;
                    }
                }
            } else {
                if (first && !arg.isOptional) {
                    ss << " " << arg.name << " value";
                    first = false;
                }
            }
        }
        ss << "\n";
        
        return ss.str();
    }

    std::string demangle(const std::string& mangled) const {
    #ifdef __CMDPARSER_HAS_CXA_DEMANGLE
        int status = -1;
        char* result = abi::__cxa_demangle(mangled.c_str(), nullptr, nullptr, &status);
        if (status == 0 && result != nullptr) {
            std::string demangled(result);
            std::free(result);
            return demangled;
        }
        // 反修饰失败时，确保释放可能分配的内存（status != 0 时 result 通常为 null）
        if (result) std::free(result);
    #endif
        return mangled;
    }

    // 设置大小写敏感
    void setCaseSensitive(bool sensitive) { caseSensitive_ = sensitive; }

    // 获取所有命令名
    std::vector<std::string> getCommandNames() const {
        std::vector<std::string> names;
        for (const auto& pair : commands_) {
            names.push_back(pair.first);
        }
        return names;
    }
};
} // namespace cmdparser

#undef __CMDPARSER_CPP_STANDARD
#undef __CMDPARSER_HAS_CXA_DEMANGLE
#undef CMDPARSER_DEBUG_PRINT