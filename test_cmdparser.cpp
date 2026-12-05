#include "cmdparser.hpp"

#include <gtest/gtest.h>
#include <sstream>
#include <cmath>

using namespace cmdparser;

// ============================================================================
// Test Fixtures
// ============================================================================

class CmdParserTest : public ::testing::Test
{
protected:
    CommandParser parser{"testcli"};

    void SetUp() override
    {
        // Register a basic command for testing
        parser.registerCommand("greet")
            .description("Greet someone")
            .argument<std::string>("-n")
            .flag("-u")
            .execute([](CommandArgument &args) -> bool
                     { return true; });

        parser.registerCommand("add")
            .description("Add numbers")
            .argument<int>("-a")
            .argument<int>("-b")
            .execute([](CommandArgument &args) -> bool
                     { return true; });

        parser.registerCommand("echo")
            .description("Echo positional args")
            .positional<std::string>("msg")
            .positionalOptional<std::string>("extra")
            .execute([](CommandArgument &args) -> bool
                     { return true; });
    }
};

// ============================================================================
// Command Registration Tests
// ============================================================================

TEST_F(CmdParserTest, RegisterCommand)
{
    EXPECT_NO_THROW({
        parser.registerCommand("test");
    });
}

TEST_F(CmdParserTest, RegisterDuplicateCommand)
{
    EXPECT_THROW({ parser.registerCommand("greet"); }, exceptions::DuplicateCommand);
}

TEST_F(CmdParserTest, RegisterAlias)
{
    EXPECT_NO_THROW({
        parser.registerAlias("gr", "greet");
    });
}

TEST_F(CmdParserTest, RegisterAliasToUnknownCommand)
{
    EXPECT_THROW({ parser.registerAlias("xyz", "nonexistent"); }, exceptions::UnknownCommand);
}

TEST_F(CmdParserTest, DuplicateArgumentName)
{
    EXPECT_THROW({
        parser.registerCommand("dup")
            .argument<std::string>("-m")
            .argument<int>("-m");  // ❌
    }, exceptions::DuplicateArgument);
}

TEST_F(CmdParserTest, AliasConflictsWithArgumentName)
{
    EXPECT_THROW({
        parser.registerCommand("conflict")
            .argument<std::string>("--message")
                .alias("-m")
            .flag("-m");  // ❌ -m 已经是别名
    }, exceptions::DuplicateArgument);
}

TEST_F(CmdParserTest, AliasConflictsWithAnotherAlias)
{
    EXPECT_THROW({
        parser.registerCommand("conflict2")
            .argument<std::string>("--message")
                .alias("-m")
            .argument<int>("--count")
                .alias("-m");  // ❌ -m 已经被用过了
    }, exceptions::DuplicateArgumentAlias);
}

TEST_F(CmdParserTest, AliasSameAsOwnName)
{
    EXPECT_THROW({
        parser.registerCommand("self_conflict")
            .argument<std::string>("--message")
                .alias("--message");  // ❌ 别名和主名称相同
    }, exceptions::DuplicateArgument);
}

// ============================================================================
// Basic Parsing Tests
// ============================================================================

TEST_F(CmdParserTest, ParseKnownCommand)
{
    const char *argv[] = {"testcli", "greet", "-n", "World"};
    EXPECT_TRUE(parser.parse(4, const_cast<char **>(argv)));
}

TEST_F(CmdParserTest, ParseUnknownCommand)
{
    const char *argv[] = {"testcli", "unknown"};
    EXPECT_THROW({ parser.parse(2, const_cast<char **>(argv)); }, exceptions::UnknownCommand);
}

TEST_F(CmdParserTest, ParseEmptyCommand)
{
    EXPECT_THROW({ parser.parse(""); }, exceptions::InvalidCommandSyntax);
}

TEST_F(CmdParserTest, ParseCommandLineString)
{
    EXPECT_TRUE(parser.parse("greet -n Alice"));
}

TEST_F(CmdParserTest, ParseDosStyleOption)
{
    parser.registerCommand("test_dos")
        .flag("/a")
        .flag("/b")
        .argument<std::string>("/m")
        .execute([](CommandArgument &args) -> bool {
            EXPECT_TRUE(args.has("/a"));
            EXPECT_TRUE(args.has("/b"));
            EXPECT_EQ(args.get<std::string>("/m"), "Hello");
            return true;
        });
    EXPECT_TRUE(parser.parse("test_dos /a /b /m Hello"));
}

// ============================================================================
// Argument Retrieval Tests
// ============================================================================

class ArgRetrievalTest : public CmdParserTest
{
protected:
    bool stringArgCaptured = false;
    std::string capturedString;
    bool boolArgCaptured = false;
    bool capturedBool = false;

    void SetUp() override
    {
        parser.registerCommand("capture")
            .argumentOptional<std::string>("-s")
            .flag("-f")
            .execute([this](CommandArgument &args) -> bool
                     {
                if (args.has("-s")) {
                    stringArgCaptured = true;
                    capturedString = args.get<std::string>("-s");
                }
                if (args.has("-f")) {
                    boolArgCaptured = true;
                    capturedBool = args.get<bool>("-f");
                }
                return true; });
    }
};

TEST_F(ArgRetrievalTest, GetStringArgument)
{
    const char *argv[] = {"testcli", "capture", "-s", "test_value"};
    parser.parse(4, const_cast<char **>(argv));

    EXPECT_TRUE(stringArgCaptured);
    EXPECT_EQ(capturedString, "test_value");
}

TEST_F(ArgRetrievalTest, GetBoolFlag)
{
    const char *argv[] = {"testcli", "capture", "-f"};
    parser.parse(3, const_cast<char **>(argv));

    EXPECT_TRUE(boolArgCaptured);
    EXPECT_TRUE(capturedBool);
}

TEST_F(ArgRetrievalTest, ArgumentNotFound)
{
    const char *argv[] = {"testcli", "capture"};
    parser.parse(2, const_cast<char **>(argv));

    EXPECT_FALSE(stringArgCaptured);
}

TEST_F(ArgRetrievalTest, HasArgument)
{
    const char *argv[] = {"testcli", "capture", "-s", "value"};
    parser.parse(3, const_cast<char **>(argv));

    // The handler should have access to args
}

// ============================================================================
// Positional Arguments Tests
// ============================================================================

TEST_F(CmdParserTest, PositionalArgumentParsing)
{
    bool executed = false;
    parser.registerCommand("pos")
        .positional<std::string>("name")
        .execute([&executed](CommandArgument &args) -> bool
                 {
            EXPECT_EQ(args.getPositional<std::string>(0), "testfile");
            EXPECT_EQ(args.positionalCount(), 1);
            executed = true;
            return true; });

    const char *argv[] = {"testcli", "pos", "testfile"};
    EXPECT_TRUE(parser.parse(3, const_cast<char **>(argv)));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, PositionalArgumentIndexOutOfRange)
{
    bool executed = false;
    parser.registerCommand("pos2")
        .positional<std::string>("name")
        .execute([&executed](CommandArgument &args) -> bool
                 {
            EXPECT_THROW({
                args.getPositional<std::string>(10);
            }, exceptions::InvalidCommandSyntax);
            executed = true;
            return true; });

    const char *argv[] = {"testcli", "pos2", "testfile"};
    parser.parse(3, const_cast<char **>(argv));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, TooManyPositionalArguments)
{
    parser.registerCommand("pos3")
        .positional<std::string>("name")
        .execute([](CommandArgument &args) -> bool
                 {
            return true; });
    EXPECT_THROW(parser.parse("pos3 a b"), exceptions::InvalidCommandSyntax);
}

TEST_F(CmdParserTest, DoubleDashStopParsing)
{
    bool executed = false;
    parser.registerCommand("test")
        .argument<std::string>("-n")
        .positional<std::string>("file")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.get<std::string>("-n"), "hello");
            EXPECT_EQ(args.getPositional<std::string>(0), "--file-with-dash.txt");
            executed = true;
            return true;
        });
    
    EXPECT_TRUE(parser.parse("test -n hello -- --file-with-dash.txt"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, DoubleDashStopParsingPlus)
{
    bool executed = false;
    parser.registerCommand("test_plus")
        .argument<std::string>("-n")
        .flag("-a")
        .flag("-b")
        .flag("-c")
        .flag("-d")
        .flag("-e")
        .positional<std::string>("file")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_FALSE(args.has("-c"));
            EXPECT_FALSE(args.has("-d"));
            EXPECT_FALSE(args.has("-e"));
            EXPECT_EQ(args.get<std::string>("-n"), "hello");
            EXPECT_EQ(args.getPositional<std::string>(0), "-ced");
            executed = true;
            return true;
        });
    
    EXPECT_TRUE(parser.parse("test_plus -abn hello -- -ced"));
    EXPECT_TRUE(executed);
}

// ============================================================================
// Quoted String Tests
// ============================================================================

TEST_F(CmdParserTest, ParseQuotedString)
{
    bool executed = false;
    parser.registerCommand("quote")
        .argument<std::string>("-m")
        .execute([&executed](CommandArgument &args) -> bool
                 {
            EXPECT_EQ(args.get<std::string>("-m"), "hello world");
            executed = true;
            return true; });

    EXPECT_TRUE(parser.parse("quote -m \"hello world\""));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, ParseSingleQuotedString)
{
    bool executed = false;
    parser.registerCommand("quote2")
        .argument<std::string>("-m")
        .execute([&executed](CommandArgument &args) -> bool
                 {
            EXPECT_EQ(args.get<std::string>("-m"), "single quoted");
            executed = true;
            return true; });

    EXPECT_TRUE(parser.parse("quote2 -m 'single quoted'"));
    EXPECT_TRUE(executed);
}

// ============================================================================
// Command Alias Tests
// ============================================================================

TEST_F(CmdParserTest, ParseViaAlias)
{
    bool executed = false;
    parser.registerCommand("aliastest")
        .argument<std::string>("-n")
        .execute([&executed](CommandArgument &args) -> bool
                 {
            EXPECT_EQ(args.get<std::string>("-n"), "via_alias");
            executed = true;
            return true; });

    parser.registerAlias("at", "aliastest");

    const char *argv[] = {"testcli", "at", "-n", "via_alias"};
    EXPECT_TRUE(parser.parse(4, const_cast<char **>(argv)));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, ArgumentAlias)
{
    bool executed = false;
    parser.registerCommand("alias_test")
        .argument<std::string>("--message")
            .alias("-m")
            .alias("--msg")
        .flag("--verbose")
            .alias("-v")
        .execute([&executed](CommandArgument& args) -> bool {
            // 通过主名称获取值
            EXPECT_EQ(args.get<std::string>("--message"), "hello");
            // 别名不应该能直接 get（因为存储用的是主名称）
            EXPECT_FALSE(args.has("-m"));  // 别名不在 args 里
            EXPECT_TRUE(args.has("--verbose"));
            executed = true;
            return true;
        });
    
    // 用户可以使用别名
    EXPECT_TRUE(parser.parse("alias_test -m hello -v"));
    EXPECT_TRUE(executed);
    
    // 也可以使用主名称
    executed = false;
    EXPECT_TRUE(parser.parse("alias_test --message hello --verbose"));
    EXPECT_TRUE(executed);
    
    // 混合使用
    executed = false;
    EXPECT_TRUE(parser.parse("alias_test --msg hello -v"));
    EXPECT_TRUE(executed);
}

// ============================================================================
// v2 新特性测试：变长位置参数
// ============================================================================

TEST_F(CmdParserTest, VariadicPositionalBasic)
{
    bool executed = false;
    parser.registerCommand("variadic")
        .positional<std::string>("files...")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.positionalCount(), 3);
            EXPECT_EQ(args.getPositional<std::string>(0), "a.txt");
            EXPECT_EQ(args.getPositional<std::string>(1), "b.txt");
            EXPECT_EQ(args.getPositional<std::string>(2), "c.txt");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("variadic a.txt b.txt c.txt"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, VariadicPositionalWithZeroArgs)
{
    bool executed = false;
    parser.registerCommand("variadic_zero")
        .positionalOptional<std::string>("files...")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.positionalCount(), 0);
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("variadic_zero"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, VariadicPositionalWithZeroArgsError)
{
    bool executed = false;
    parser.registerCommand("variadic_zero")
        .positional<std::string>("files...")  // 至少1个
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.positionalCount(), 0);
            executed = true;
            return true;
        });

    EXPECT_THROW(parser.parse("variadic_zero"), exceptions::MissingRequiredArgument);
}

TEST_F(CmdParserTest, VariadicPositionalWithRequiredAndVariadic)
{
    bool executed = false;
    parser.registerCommand("variadic_mixed")
        .positional<std::string>("first")
        .positional<int>("numbers...")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.positionalCount(), 4);
            EXPECT_EQ(args.getPositional<std::string>(0), "file");
            EXPECT_EQ(args.getPositional<int>(1), 1);
            EXPECT_EQ(args.getPositional<int>(2), 2);
            EXPECT_EQ(args.getPositional<int>(3), 3);
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("variadic_mixed file 1 2 3"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, VariadicPositionalWithOptionalAfterVariadic)
{
    // 变长参数后面不能有别的 positional
    EXPECT_THROW({
        parser.registerCommand("invalid_variadic")
            .positional<std::string>("files...")
            .positionalOptional<int>("extra");  // ❌ 不允许
    }, exceptions::InvalidCommandSyntax);
}

TEST_F(CmdParserTest, VariadicPositionalWithFlagsAndPositionals)
{
    bool executed = false;
    parser.registerCommand("variadic_flags")
        .flag("-v")
        .argument<std::string>("-n")
        .positional<std::string>("files...")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_TRUE(args.has("-v"));
            EXPECT_EQ(args.get<std::string>("-n"), "test");
            EXPECT_EQ(args.positionalCount(), 3);
            EXPECT_EQ(args.getPositional<std::string>(0), "a.txt");
            EXPECT_EQ(args.getPositional<std::string>(1), "b.txt");
            EXPECT_EQ(args.getPositional<std::string>(2), "c.txt");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("variadic_flags -v -n test a.txt b.txt c.txt"));
    EXPECT_TRUE(executed);
}

// ============================================================================
// v2 新特性测试：默认值
// ============================================================================

TEST_F(CmdParserTest, DefaultValueBasic)
{
    bool executed = false;
    parser.registerCommand("default_test")
        .argumentOptional<std::string>("--name")
            .defaultValue("world")
        .argumentOptional<int>("--count")
            .defaultValue(1)
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.get<std::string>("--name"), "world");
            EXPECT_EQ(args.get<int>("--count"), 1);
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("default_test"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, DefaultValueOverride)
{
    bool executed = false;
    parser.registerCommand("default_override")
        .argumentOptional<std::string>("--name")
            .defaultValue("world")
        .argumentOptional<int>("--count")
            .defaultValue(1)
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.get<std::string>("--name"), "Alice");
            EXPECT_EQ(args.get<int>("--count"), 42);
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("default_override --name Alice --count 42"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, DefaultValuePartialOverride)
{
    bool executed = false;
    parser.registerCommand("default_partial")
        .argumentOptional<std::string>("--name")
            .defaultValue("world")
        .argumentOptional<int>("--count")
            .defaultValue(1)
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.get<std::string>("--name"), "Bob");
            EXPECT_EQ(args.get<int>("--count"), 1);  // 使用默认值
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("default_partial --name Bob"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, DefaultValueWithAlias)
{
    bool executed = false;
    parser.registerCommand("default_alias")
        .argumentOptional<std::string>("--message")
            .defaultValue("hello")
            .alias("-m")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.get<std::string>("--message"), "hi");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("default_alias -m hi"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, DefaultValueOnlyForOptional)
{
    // 只有 argumentOptional 可以有默认值
    EXPECT_THROW({
        parser.registerCommand("default_required")
            .argument<std::string>("--name")
                .defaultValue("world");  // ❌ 不允许
    }, exceptions::InvalidCommandSyntax);
}

// ============================================================================
// 组合测试：变长位置参数 + 默认值
// ============================================================================

TEST_F(CmdParserTest, VariadicAndDefaults)
{
    bool executed = false;
    parser.registerCommand("variadic_defaults")
        .argumentOptional<std::string>("--prefix")
            .defaultValue("file")
            .alias("-p")
        .argumentOptional<int>("--count")
            .defaultValue(1)
            .alias("-c")
        .positional<std::string>("files...")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.get<std::string>("--prefix"), "backup");
            EXPECT_EQ(args.get<int>("--count"), 3);
            EXPECT_EQ(args.positionalCount(), 2);
            EXPECT_EQ(args.getPositional<std::string>(0), "a.txt");
            EXPECT_EQ(args.getPositional<std::string>(1), "b.txt");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("variadic_defaults -p backup -c 3 a.txt b.txt"));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, VariadicAndDefaultsAllDefault)
{
    bool executed = false;
    parser.registerCommand("variadic_all_default")
        .argumentOptional<std::string>("--prefix")
            .defaultValue("file")
        .argumentOptional<int>("--count")
            .defaultValue(1)
        .positionalOptional<std::string>("files...")
        .execute([&executed](CommandArgument& args) -> bool {
            EXPECT_EQ(args.get<std::string>("--prefix"), "file");
            EXPECT_EQ(args.get<int>("--count"), 1);
            EXPECT_EQ(args.positionalCount(), 0);
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("variadic_all_default"));
    EXPECT_TRUE(executed);
}

// ============================================================================
// Exception Tests
// ============================================================================

TEST_F(CmdParserTest, DuplicateCommandException)
{
    CommandParser p("test");
    p.registerCommand("cmd");
    EXPECT_THROW({ p.registerCommand("cmd"); }, exceptions::DuplicateCommand);
}

TEST_F(CmdParserTest, UnknownCommandException)
{
    CommandParser p("test");
    const char *argv[] = {"test", "unknown"};
    EXPECT_THROW({ p.parse(2, const_cast<char **>(argv)); }, exceptions::UnknownCommand);
}

TEST_F(CmdParserTest, ArgumentTypeMismatch)
{
    bool executed = false;
    parser.registerCommand("typecheck")
        .argument<int>("-num")
        .execute([&executed](CommandArgument &args) -> bool
                 {
            // Try to get as wrong type
            EXPECT_THROW({
                args.get<std::string>("-num");
            }, exceptions::ArgumentTypeMismatch);
            executed = true;
            return true; });

    const char *argv[] = {"testcli", "typecheck", "-num", "42"};
    parser.parse(4, const_cast<char **>(argv));
    EXPECT_TRUE(executed);
}

TEST_F(CmdParserTest, UnclosedQuote)
{
    EXPECT_THROW(parser.parse("echo \"Message"), exceptions::InvalidCommandSyntax);
}

// ============================================================================
// ArgumentValue Tests
// ============================================================================

TEST(ArgumentValueTest, DefaultConstruction)
{
    ArgumentValue av;
    EXPECT_TRUE(av.isEmpty());
}

TEST(ArgumentValueTest, StringConstruction)
{
    ArgumentValue av(std::string("test"));
    EXPECT_FALSE(av.isEmpty());
    EXPECT_EQ(av.as<std::string>(), "test");
    EXPECT_EQ(av.toString(), "test");
}

TEST(ArgumentValueTest, IntConstruction)
{
    ArgumentValue av(42);
    EXPECT_FALSE(av.isEmpty());
    EXPECT_EQ(av.as<int>(), 42);
}

TEST(ArgumentValueTest, MoveConstruction)
{
    ArgumentValue av1(std::string("move_test"));
    ArgumentValue av2(std::move(av1));

    EXPECT_TRUE(av1.isEmpty());
    EXPECT_EQ(av2.as<std::string>(), "move_test");
}

TEST(ArgumentValueTest, TypeQuery)
{
    ArgumentValue intAv(100);
    ArgumentValue strAv(std::string("test"));

    EXPECT_EQ(intAv.type(), std::type_index(typeid(int)));
    EXPECT_EQ(strAv.type(), std::type_index(typeid(std::string)));
}

// ----------------------------------------------------------------------------
// 以下为基于 std::any 后的新增能力（旧实现不支持拷贝 / 自定义类型）
// ----------------------------------------------------------------------------

TEST(ArgumentValueTest, CopyConstruction)
{
    ArgumentValue original(std::string("copy_me"));
    ArgumentValue copy(original);

    EXPECT_EQ(copy.as<std::string>(), "copy_me");
    EXPECT_EQ(original.as<std::string>(), "copy_me");  // 深拷贝，源对象仍有效
    EXPECT_EQ(copy.toString(), "copy_me");
}

TEST(ArgumentValueTest, CopyAssignment)
{
    ArgumentValue a(42);
    ArgumentValue b(std::string("old"));
    b = a;  // 旧实现中拷贝赋值被 = delete

    EXPECT_EQ(b.type(), std::type_index(typeid(int)));
    EXPECT_EQ(b.as<int>(), 42);
    EXPECT_EQ(a.as<int>(), 42);
}

TEST(ArgumentValueTest, StringLiteral)
{
    ArgumentValue av("hello");
    EXPECT_EQ(av.type(), std::type_index(typeid(std::string)));
    EXPECT_EQ(av.as<std::string>(), "hello");
}

TEST(ArgumentValueTest, SetTargetType)
{
    ArgumentValue av(std::string("123"));
    av.setTargetType(typeid(int));

    EXPECT_FALSE(av.isLazy());
    EXPECT_EQ(av.type(), std::type_index(typeid(int)));
    EXPECT_EQ(av.as<int>(), 123);
}

TEST(ArgumentValueTest, BoolConversion)
{
    ArgumentValue t(std::string("TRUE"), typeid(bool));
    ArgumentValue f(std::string("off"), typeid(bool));
    EXPECT_TRUE(t.as<bool>());
    EXPECT_FALSE(f.as<bool>());
}

TEST(ArgumentValueTest, UnsupportedTargetTypeThrows)
{
    // 没有注册转换器的目标类型：应抛出类型异常，而不是解引用空指针
    ArgumentValue av(std::string("1"), typeid(short));
    EXPECT_THROW(av.as<short>(), exceptions::ArgumentTypeMismatch);
}

// 可拷贝且支持 operator<< 的自定义类型可以直接存进 std::any
struct StreamableValue
{
    int v;
};
static std::ostream& operator<<(std::ostream& os, const StreamableValue& s)
{
    return os << "StreamableValue(" << s.v << ")";
}

TEST(ArgumentValueTest, ArbitraryTypeViaStdAny)
{
    ArgumentValue av(StreamableValue{7});
    EXPECT_EQ(av.type(), std::type_index(typeid(StreamableValue)));
    EXPECT_EQ(av.as<StreamableValue>().v, 7);
    EXPECT_EQ(av.toString(), "StreamableValue(7)");

    ArgumentValue copy = av;  // std::any 深拷贝自定义类型
    EXPECT_EQ(copy.as<StreamableValue>().v, 7);
}

// ============================================================================
// CommandArgument Tests
// ============================================================================

TEST(CommandArgumentTest, SetAndGet)
{
    CommandArgument args;
    args.set("name", std::string("John"));

    EXPECT_TRUE(args.has("name"));
    EXPECT_EQ(args.get<std::string>("name"), "John");
}

TEST(CommandArgumentTest, AddPositional)
{
    CommandArgument args;
    args.addPositional(ArgumentValue("first", typeid(std::string)));
    args.addPositional(ArgumentValue("second", typeid(std::string)));

    EXPECT_EQ(args.positionalCount(), 2);
    EXPECT_EQ(args.getPositional<std::string>(0), "first");
    EXPECT_EQ(args.getPositional<std::string>(1), "second");
}

TEST(CommandArgumentTest, GetArgumentNames)
{
    CommandArgument args;
    args.set("a", std::string("1"));
    args.set("b", std::string("2"));

    auto names = args.getArgumentNames();
    EXPECT_EQ(names.size(), 2);
}

TEST(CommandArgumentTest, SetWithConstArgumentValue)
{
    CommandArgument args;
    const ArgumentValue av(99);
    args.set("n", av);  // 旧实现会在这里抛 "Copy not supported, use move instead"

    EXPECT_TRUE(args.has("n"));
    EXPECT_EQ(args.get<int>("n"), 99);
}

TEST(CommandArgumentTest, StringLiteralValue)
{
    CommandArgument args;
    args.set("s", "literal");
    EXPECT_EQ(args.get<std::string>("s"), "literal");
}

// ============================================================================
// Custom Converter Registration Tests
// ============================================================================
struct Point
{
    int x;
    int y;
    bool operator==(const Point& o) const { return x == o.x && y == o.y; }
};

// 自定义类型：命令行格式为 "(x,y)"
static Point parsePoint(const std::string& s)
{
    int x = 0, y = 0;
    char open = 0, comma = 0, close = 0;
    std::stringstream ss(s);
    if (!(ss >> open >> x >> comma >> y >> close) ||
        open != '(' || comma != ',' || close != ')') {
        throw std::invalid_argument("Invalid Point: " + s);
    }
    return Point{x, y};
}

static std::string pointToString(const Point& p)
{
    return "(" + std::to_string(p.x) + "," + std::to_string(p.y) + ")";
}

class CustomConverterTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        cmdparser::registerConverter<Point>(parsePoint, pointToString);
    }
    void TearDown() override
    {
        cmdparser::unregisterConverter<Point>();
    }
};

TEST_F(CustomConverterTest, RegisterAndQuery)
{
    EXPECT_TRUE(cmdparser::hasConverter<Point>());
    EXPECT_TRUE(cmdparser::hasConverter<int>());   // 内建类型仍在注册表中
    EXPECT_FALSE(cmdparser::hasConverter<double*>());
}

TEST_F(CustomConverterTest, ParseFromString)
{
    ArgumentValue av(std::string("(3,4)"), typeid(Point));

    EXPECT_FALSE(av.isLazy());
    EXPECT_EQ(av.type(), std::type_index(typeid(Point)));
    EXPECT_EQ(av.as<Point>(), (Point{3, 4}));
    EXPECT_EQ(av.toString(), "(3,4)");
}

TEST_F(CustomConverterTest, ParserIntegration)
{
    CommandParser parser("custom");
    Point captured{0, 0};
    parser.registerCommand("draw")
        .argument<Point>("--point")
        .execute([&captured](CommandArgument& args) -> bool {
            captured = args.get<Point>("--point");
            return true;
        });

    EXPECT_TRUE(parser.parse("draw --point (1,2)"));
    EXPECT_EQ(captured, (Point{1, 2}));
}

TEST_F(CustomConverterTest, PositionalIntegration)
{
    CommandParser parser("custom");
    Point captured{0, 0};
    parser.registerCommand("draw")
        .positional<Point>("point")
        .execute([&captured](CommandArgument& args) -> bool {
            captured = args.getPositional<Point>(0);
            return true;
        });

    EXPECT_TRUE(parser.parse("draw (8,9)"));
    EXPECT_EQ(captured, (Point{8, 9}));
}

TEST_F(CustomConverterTest, DefaultValueRoundTrip)
{
    CommandParser parser("custom");
    Point captured{-1, -1};
    parser.registerCommand("draw")
        .argumentOptional<Point>("--origin").defaultValue(Point{0, 0})
        .execute([&captured](CommandArgument& args) -> bool {
            captured = args.get<Point>("--origin");
            return true;
        });

    // defaultValue 用注册的 stringify 序列化，解析时再由注册的 parse 还原
    EXPECT_TRUE(parser.parse("draw"));
    EXPECT_EQ(captured, (Point{0, 0}));
}

TEST_F(CustomConverterTest, CustomStringifyForDirectValues)
{
    // 直接 set() 存入的值，toString()/dump() 也应使用注册的 stringify
    ArgumentValue av(Point{5, 6});
    EXPECT_EQ(av.as<Point>(), (Point{5, 6}));
    EXPECT_EQ(av.toString(), "(5,6)");
}

TEST_F(CustomConverterTest, ClassLevelRegistrationApi)
{
    EXPECT_TRUE(ArgumentValue::hasConverter<Point>());
    ArgumentValue::registerConverter<Point>(parsePoint, pointToString);
    EXPECT_TRUE(ArgumentValue::hasConverter<Point>());
}

TEST_F(CustomConverterTest, DefaultStringifyFallback)
{
    struct NoStream { int v; };   // 不可流输出，且只注册 parse
    cmdparser::registerConverter<NoStream>(
        [](const std::string& s) { return NoStream{std::stoi(s)}; });

    ArgumentValue av(std::string("7"), typeid(NoStream));
    EXPECT_EQ(av.as<NoStream>().v, 7);
    EXPECT_EQ(av.toString().substr(0, 1), "<");

    cmdparser::unregisterConverter<NoStream>();
}

TEST_F(CustomConverterTest, UnregisterDisablesConversion)
{
    EXPECT_TRUE(cmdparser::unregisterConverter<Point>());
    EXPECT_FALSE(cmdparser::hasConverter<Point>());

    ArgumentValue av(std::string("(1,2)"), typeid(Point));
    EXPECT_THROW(av.as<Point>(), exceptions::ArgumentTypeMismatch);
}

// ============================================================================
// Integration Tests
// ============================================================================

TEST(IntegrationTest, FullWorkflow)
{
    CommandParser parser("git");
    std::string expectedCommitMessage = "Initial commit";

    // Register commit command
    parser.registerCommand("commit")
        .description("Commit changes")
        .argument<std::string>("-m")
        .flag("-a")
        .execute([&expectedCommitMessage](CommandArgument &args) -> bool
                 {
            EXPECT_EQ(args.get<std::string>("-m"), expectedCommitMessage);
            EXPECT_FALSE(args.has("-a"));
            return true; });

    // Register push command
    parser.registerCommand("push")
        .description("Push changes")
        .flag("--force")
        .positional<std::string>("branch")
        .execute([](CommandArgument &args) -> bool
                 {
            EXPECT_EQ(args.getPositional<std::string>(0), "main");
            EXPECT_TRUE(args.has("--force"));
            return true; });

    // Test commit
    EXPECT_TRUE(parser.parse("commit -m \"Initial commit\""));

    // Test push with force
    EXPECT_TRUE(parser.parse("push --force main"));

    // Test alias
    expectedCommitMessage = "Quick fix";
    parser.registerAlias("ci", "commit");
    EXPECT_TRUE(parser.parse("ci -m \"Quick fix\""));
}

TEST(IntegrationTest, ShellCommandParsing)
{
    CommandParser parser("shell");

    bool executed = false;
    parser.registerCommand("run")
        .argument<std::string>("-c")
        .execute([&executed](CommandArgument &args) -> bool
                 {
            EXPECT_EQ(args.get<std::string>("-c"), "echo hello world");
            executed = true;
            return true; });

    EXPECT_TRUE(parser.parse("run -c \"echo hello world\""));
    EXPECT_TRUE(executed);
}

// ============================================================================
// ShortOption Tests
// ============================================================================

TEST(ShortOptionTest, ExpandShortOptions) {
    CommandParser parser("shorttest");
    bool executed = false;
    parser.registerCommand("test")
        .flag("-a")
        .flag("-b")
        .flag("-c")
        .execute([&executed](CommandArgument &args) -> bool
        {
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_TRUE(args.has("-c"));
            executed = true;
            return true; 
    });
    EXPECT_TRUE(parser.parse("test -abc"));
    EXPECT_TRUE(executed);
}

TEST(ShortOptionTest, ExpandShortOptionsWithStringArgument) {
    CommandParser parser("shorttest2");
    bool executed = false;
    parser.registerCommand("test")
        .flag("-a")
        .flag("-b")
        .argument<std::string>("-c")
        .execute([&executed](CommandArgument &args) -> bool
        {
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_TRUE(args.has("-c"));
            EXPECT_EQ(args.get<std::string>("-c"), "Short Option Expand Test");
            executed = true;
            return true; 
    });
    EXPECT_TRUE(parser.parse("test -abc \"Short Option Expand Test\""));
    EXPECT_TRUE(executed);
}

TEST(ShortOptionTest, ExpandShortOptionsWithIntArgument) {
    CommandParser parser("shorttest2");
    bool executed = false;
    parser.registerCommand("test")
        .flag("-a")
        .flag("-b")
        .argument<int>("-c")
        .execute([&executed](CommandArgument &args) -> bool
        {
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_TRUE(args.has("-c"));
            EXPECT_EQ(args.get<int>("-c"), 114514);
            executed = true;
            return true; 
    });
    EXPECT_TRUE(parser.parse("test -bac 114514"));
    EXPECT_TRUE(executed);
}

TEST(ShortOptionTest, ExpandShortOptionWithAppendedValue) {
    CommandParser parser("system");
    std::string expectedUserName = "amy";
    parser.registerCommand("login")
        .argument<std::string>("-u")
        .execute([&expectedUserName](CommandArgument &args) -> bool
        {
            EXPECT_TRUE(args.has("-u"));
            EXPECT_EQ(args.get<std::string>("-u"), expectedUserName);
            return true;
        });
    EXPECT_TRUE(parser.parse("login -uamy"));
}

TEST(ShortOptionTest, LoginWithCombinedShortOptionsAndAppendedValue) {
    CommandParser parser("system");
    bool i_flag = false;
    std::string expectedUserName = "very_long_user_name";

    parser.registerCommand("login")
    .flag("-i")
    .argument<std::string>("-u")
    .execute([&i_flag, &expectedUserName](CommandArgument &args) -> bool
    {
        EXPECT_TRUE(args.has("-i"));
        EXPECT_TRUE(args.has("-u"));
        EXPECT_TRUE(args.get<bool>("-i"));
        EXPECT_EQ(args.get<std::string>("-u"), expectedUserName);
        i_flag = true;
        return true;
    });

    EXPECT_TRUE(parser.parse("login -iuvery_long_user_name"));
    EXPECT_TRUE(i_flag);
}

TEST(ShortOptionTest, ExpandComplexShortOptionsWithMixedFlagsAndIntArgument) {
    CommandParser parser("shorttest2");
    bool executed = false;

    parser.registerCommand("test")
    .flag("-a")
    .flag("-b")
    .argument<int>("-i")
    .flag("-c")
    .flag("-d")
    .flag("-e")
    .execute([&executed](CommandArgument &args) -> bool
    {
        // 验证所有 flag 都存在
        EXPECT_TRUE(args.has("-a"));
        EXPECT_TRUE(args.has("-b"));
        EXPECT_TRUE(args.has("-c"));
        EXPECT_TRUE(args.has("-d"));
        EXPECT_TRUE(args.has("-e"));

        // 验证 -i 存在且有正确的值
        EXPECT_TRUE(args.has("-i"));
        EXPECT_EQ(args.get<int>("-i"), 42);

        executed = true;
        return true;
    });

    EXPECT_TRUE(parser.parse("test -abi 42 -cde"));
    EXPECT_TRUE(executed);
}

// ============================================================================
// 测试：类型自动转换
// ============================================================================

TEST(TypeConversionTest, ParseIntValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    int intValue = 0;

    parser.registerCommand("test")
        .argument<int>("-n")
        .execute([&executed, &intValue](cmdparser::CommandArgument& args) -> bool {
            intValue = args.get<int>("-n");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -n 42"));
    EXPECT_EQ(intValue, 42);

    EXPECT_TRUE(parser.parse("test -n -114514"));
    EXPECT_EQ(intValue, -114514);

    EXPECT_TRUE(parser.parse("test -n 0"));
    EXPECT_EQ(intValue, 0);
}

TEST(TypeConversionTest, ParseLongValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    long longValue = 0;

    parser.registerCommand("test")
        .argument<long>("-l")
        .execute([&executed, &longValue](cmdparser::CommandArgument& args) -> bool {
            longValue = args.get<long>("-l");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -l 1234567890"));
    EXPECT_EQ(longValue, 1234567890L);

    // On some platform, long = 32-bit
    EXPECT_TRUE(parser.parse("test -l -2147483647"));
    EXPECT_EQ(longValue, -2147483647L);
}

TEST(TypeConversionTest, ParseUnsignedLongValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    unsigned long longValue = 0;

    parser.registerCommand("test")
        .argument<unsigned long>("-l")
        .execute([&executed, &longValue](cmdparser::CommandArgument& args) -> bool {
            longValue = args.get<unsigned long>("-l");
            executed = true;
            return true;
        });

    // On some platform, unsigned long = 32-bit (too)
    EXPECT_TRUE(parser.parse("test -l 2147483650"));
    EXPECT_EQ(longValue, 2147483650UL);

    // Same as above
    EXPECT_TRUE(parser.parse("test -l 4294967294"));
    EXPECT_EQ(longValue, 4294967294UL);
}

TEST(TypeConversionTest, ParseLongLongValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    long long longValue = 0;

    parser.registerCommand("test")
        .argument<long long>("-l")
        .execute([&executed, &longValue](cmdparser::CommandArgument& args) -> bool {
            longValue = args.get<long long>("-l");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -l 999999999999"));
    EXPECT_EQ(longValue, 999999999999LL);

    EXPECT_TRUE(parser.parse("test -l -1999999999999"));
    EXPECT_EQ(longValue, -1999999999999LL);
}

TEST(TypeConversionTest, ParseUnsignedLongLongValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    unsigned long long longValue = 0;

    parser.registerCommand("test")
        .argument<unsigned long long>("-l")
        .execute([&executed, &longValue](cmdparser::CommandArgument& args) -> bool {
            longValue = args.get<unsigned long long>("-l");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -l 9223372036854775999"));
    EXPECT_EQ(longValue, 9223372036854775999ULL);

    EXPECT_TRUE(parser.parse("test -l 18446744073709551614"));
    EXPECT_EQ(longValue, 18446744073709551614ULL);
}

TEST(TypeConversionTest, ParseFloatValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    float floatValue = 0.0f;

    parser.registerCommand("test")
        .argument<float>("-f")
        .execute([&executed, &floatValue](cmdparser::CommandArgument& args) -> bool {
            floatValue = args.get<float>("-f");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -f 3.14159"));
    EXPECT_FLOAT_EQ(floatValue, 3.14159f);

    EXPECT_TRUE(parser.parse("test -f -2.71828"));
    EXPECT_FLOAT_EQ(floatValue, -2.71828f);

    EXPECT_TRUE(parser.parse("test -f 1.0e-5"));
    EXPECT_FLOAT_EQ(floatValue, 1.0e-5f);
}

TEST(TypeConversionTest, ParseDoubleValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    double doubleValue = 0.0;

    parser.registerCommand("test")
        .argument<double>("-d")
        .execute([&executed, &doubleValue](cmdparser::CommandArgument& args) -> bool {
            doubleValue = args.get<double>("-d");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -d 3.141592653589793"));
    EXPECT_DOUBLE_EQ(doubleValue, 3.141592653589793);

    EXPECT_TRUE(parser.parse("test -d -2.718281828459045"));
    EXPECT_DOUBLE_EQ(doubleValue, -2.718281828459045);

    EXPECT_TRUE(parser.parse("test -d 1.234e-10"));
    EXPECT_DOUBLE_EQ(doubleValue, 1.234e-10);
}

TEST(TypeConversionTest, ParseSizeValues) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    size_t intValue = 0;

    parser.registerCommand("test")
        .argument<size_t>("-n")
        .execute([&executed, &intValue](cmdparser::CommandArgument& args) -> bool {
            intValue = args.get<size_t>("-n");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -n 42"));
    EXPECT_EQ(intValue, (size_t)42);

    EXPECT_TRUE(parser.parse("test -n 114514"));
    EXPECT_EQ(intValue, (size_t)114514);

    EXPECT_TRUE(parser.parse("test -n 3"));
    EXPECT_EQ(intValue, (size_t)3);
}

TEST(TypeConversionTest, ParseMixedTypes) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    int intVal = 0;
    float floatVal = 0.0f;
    std::string strVal;
    bool boolVal = false;

    parser.registerCommand("test")
        .argument<int>("-i")
        .argument<float>("-f")
        .argument<std::string>("-s")
        .flag("-b")
        .execute([&executed, &intVal, &floatVal, &strVal, &boolVal]
                 (cmdparser::CommandArgument& args) -> bool {
            intVal = args.get<int>("-i");
            floatVal = args.get<float>("-f");
            strVal = args.get<std::string>("-s");
            boolVal = args.has("-b");
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("test -i 42 -f 3.14 -s hello -b"));
    EXPECT_EQ(intVal, 42);
    EXPECT_FLOAT_EQ(floatVal, 3.14f);
    EXPECT_EQ(strVal, "hello");
    EXPECT_TRUE(boolVal);

    EXPECT_TRUE(parser.parse("test -i -100 -f -0.001 -s world"));
    EXPECT_EQ(intVal, -100);
    EXPECT_FLOAT_EQ(floatVal, -0.001f);
    EXPECT_EQ(strVal, "world");
    EXPECT_FALSE(boolVal);
}

TEST(TypeConversionTest, InvalidConversionThrows) {
    cmdparser::CommandParser parser("test");
    bool executed = false;

    parser.registerCommand("test")
        .argument<int>("-i")
        .execute([&executed](cmdparser::CommandArgument& args) -> bool {
            // 不应该到达这里
            executed = true;
            return true;
        });

    // 无效的整数
    EXPECT_THROW(parser.parse("test -i abc"), cmdparser::exceptions::InvalidCommandSyntax);

    // 无效的浮点数
    parser.registerCommand("test2")
        .argument<float>("-f")
        .execute([&executed](cmdparser::CommandArgument& args) -> bool {
            executed = true;
            return true;
        });

    EXPECT_THROW(parser.parse("test2 -f not-a-number"), cmdparser::exceptions::InvalidCommandSyntax);
    EXPECT_THROW(parser.parse("test2 -f NaN"), cmdparser::exceptions::InvalidCommandSyntax);
    EXPECT_THROW(parser.parse("test2 -f nullptr"), cmdparser::exceptions::InvalidCommandSyntax);
}

TEST(TypeConversionTest, ShortOptionWithAppendedTypeConversion) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    int intVal = 0;

    parser.registerCommand("test")
        .argument<int>("-n")
        .flag("-v")
        .execute([&executed, &intVal](cmdparser::CommandArgument& args) -> bool {
            intVal = args.get<int>("-n");
            EXPECT_TRUE(args.has("-v"));
            executed = true;
            return true;
        });

    // -vn42 展开为 -v (bool) + -n (int) 且值紧跟在后面
    EXPECT_TRUE(parser.parse("test -vn42"));
    EXPECT_EQ(intVal, 42);
    EXPECT_TRUE(executed);

    // 再次测试其他值
    executed = false;
    EXPECT_TRUE(parser.parse("test -vn -114514"));
    EXPECT_EQ(intVal, -114514);
    EXPECT_TRUE(executed);
}

TEST(TypeConversionTest, ShortOptionGroupWithMultipleTypes) {
    cmdparser::CommandParser parser("test");
    bool executed = false;
    bool flagA = false;
    int intVal = 0;
    float floatVal = 0.0f;
    bool flagB = false;

    parser.registerCommand("test")
        .flag("-a")
        .argument<int>("-i")
        .argument<float>("-f")
        .flag("-b")
        .execute([&executed, &flagA, &intVal, &floatVal, &flagB]
                 (cmdparser::CommandArgument& args) -> bool {
            flagA = args.get<bool>("-a");
            intVal = args.get<int>("-i");
            floatVal = args.get<float>("-f");
            flagB = args.has("-b");
            executed = true;
            return true;
        });

    // -aif3.14b 展开为 -a (bool) + -i (int) + -f (float) + -b (bool)
    EXPECT_TRUE(parser.parse("test -ai42 -bf3.14"));
    EXPECT_TRUE(flagA);
    EXPECT_EQ(intVal, 42);
    EXPECT_FLOAT_EQ(floatVal, 3.14f);
    EXPECT_TRUE(flagB);
    EXPECT_TRUE(executed);

    // 测试负数
    executed = false;
    EXPECT_TRUE(parser.parse("test -ai-114514 -bf-2.718"));
    EXPECT_TRUE(flagA);
    EXPECT_EQ(intVal, -114514);
    EXPECT_FLOAT_EQ(floatVal, -2.718f);
    EXPECT_TRUE(flagB);
    EXPECT_TRUE(executed);
}

// ============================================================================
// 压力测试
// ============================================================================

class StressTest : public ::testing::Test
{
protected:
    CommandParser parser{"stresscli"};

    void SetUp() override
    {
        // 注册一个包含大量标志和少量带参数选项的命令
        parser.registerCommand("stress")
            .flag("-a")
            .flag("-b")
            .flag("-c")
            .flag("-d")
            .flag("-e")
            .flag("-f")
            .flag("-g")
            .flag("-h")
            .argument<int>("-i")          // i 需要参数
            .flag("-j")
            .flag("-k")
            .flag("-l")
            .flag("-m")
            .flag("-n")
            .flag("-o")
            .flag("-p")
            .flag("-q")
            .flag("-r")
            .flag("-s")
            .flag("-t")
            .flag("-u")
            .flag("-v")
            .argument<std::string>("-w")  // w 需要参数
            .flag("-x")
            .flag("-y")
            .flag("-z")
            .execute([](CommandArgument &args) -> bool {
                // 验证所有标志
                EXPECT_TRUE(args.has("-a"));
                EXPECT_TRUE(args.has("-b"));
                EXPECT_TRUE(args.has("-c"));
                EXPECT_TRUE(args.has("-d"));
                EXPECT_TRUE(args.has("-e"));
                EXPECT_TRUE(args.has("-f"));
                EXPECT_TRUE(args.has("-g"));
                EXPECT_TRUE(args.has("-h"));
                EXPECT_TRUE(args.has("-i"));
                EXPECT_EQ(args.get<int>("-i"), 12345);
                EXPECT_TRUE(args.has("-j"));
                EXPECT_TRUE(args.has("-k"));
                EXPECT_TRUE(args.has("-l"));
                EXPECT_TRUE(args.has("-m"));
                EXPECT_TRUE(args.has("-n"));
                EXPECT_TRUE(args.has("-o"));
                EXPECT_TRUE(args.has("-p"));
                EXPECT_TRUE(args.has("-q"));
                EXPECT_TRUE(args.has("-r"));
                EXPECT_TRUE(args.has("-s"));
                EXPECT_TRUE(args.has("-t"));
                EXPECT_TRUE(args.has("-u"));
                EXPECT_TRUE(args.has("-v"));
                EXPECT_TRUE(args.has("-w"));
                EXPECT_EQ(args.get<std::string>("-w"), "hello");
                EXPECT_TRUE(args.has("-x"));
                EXPECT_TRUE(args.has("-y"));
                EXPECT_TRUE(args.has("-z"));
                return true;
            });
    }
};

// 测试1：带参数选项使用追加值形式（-i12345 -whello）
TEST_F(StressTest, ShortOptionsWithAppendedValues)
{
    // 像 GNU getopt 那样：-abcdefghi12345 -jklmnopqrstuvwhello -xyz
    // i 的参数是 12345，w 的参数是 hello
    EXPECT_TRUE(parser.parse("stress -abcdefghi12345 -jklmnopqrstuvwhello -xyz"));
}

// 测试2：带参数选项使用空格分隔
TEST_F(StressTest, ShortOptionsWithSpaceSeparatedValues)
{
    EXPECT_TRUE(parser.parse("stress -abcdefgh -i 12345 -jklmnopqrstuv -w hello -xyz"));
}

// 测试3：短选项分组 + 追加值混合
TEST_F(StressTest, MixedShortOptionGroups)
{
    EXPECT_TRUE(parser.parse("stress -abc -defghi12345 -jklmnopqrstuvwhello -xyz"));
    EXPECT_TRUE(parser.parse("stress -afdecb -ghi12345 -jklmxnopqyrstuvzwhello"));
}

// 测试4：只有标志，没有带参数选项
TEST_F(StressTest, FlagsOnlyShortOptions)
{
    // 注册一个全部是标志的命令
    parser.registerCommand("flags_only")
        .flag("-a")
        .flag("-b")
        .flag("-c")
        .flag("-d")
        .flag("-e")
        .flag("-f")
        .flag("-g")
        .flag("-h")
        .flag("-i")
        .flag("-j")
        .flag("-k")
        .flag("-l")
        .flag("-m")
        .flag("-n")
        .flag("-o")
        .flag("-p")
        .flag("-q")
        .flag("-r")
        .flag("-s")
        .flag("-t")
        .execute([](CommandArgument &args) -> bool {
            // 验证所有标志
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_TRUE(args.has("-c"));
            EXPECT_TRUE(args.has("-d"));
            EXPECT_TRUE(args.has("-e"));
            EXPECT_TRUE(args.has("-f"));
            EXPECT_TRUE(args.has("-g"));
            EXPECT_TRUE(args.has("-h"));
            EXPECT_TRUE(args.has("-i"));
            EXPECT_TRUE(args.has("-j"));
            EXPECT_TRUE(args.has("-k"));
            EXPECT_TRUE(args.has("-l"));
            EXPECT_TRUE(args.has("-m"));
            EXPECT_TRUE(args.has("-n"));
            EXPECT_TRUE(args.has("-o"));
            EXPECT_TRUE(args.has("-p"));
            EXPECT_TRUE(args.has("-q"));
            EXPECT_TRUE(args.has("-r"));
            EXPECT_TRUE(args.has("-s"));
            EXPECT_TRUE(args.has("-t"));
            return true;
        });

    // 可以一口气展开所有标志（因为没有带参数的选项）
    EXPECT_TRUE(parser.parse("flags_only -abcdefghijklmnopqrst"));
}

// ============================================================================
// 压力测试：大量短选项的多种组合方式
// ============================================================================

TEST_F(StressTest, VariousShortOptionCombinations)
{
    // 各种合理的组合方式
    EXPECT_TRUE(parser.parse("stress -abcdefghi12345 -jklmnopqrstuvwhello -xyz"));
    EXPECT_TRUE(parser.parse("stress -abcdefghi12345 -jklmnopqrstuvwhello -xyz"));
    EXPECT_TRUE(parser.parse("stress -abcdefgh -i12345 -jklmnopqrstuv -whello -xyz"));
    EXPECT_TRUE(parser.parse("stress -abc -def -ghi12345 -jkl -mnopqrstuvwhello -xyz"));
}

// ============================================================================
// 压力测试：大量参数（每个都带独立参数）
// ============================================================================

TEST_F(StressTest, ManyArgumentsWithValues)
{
    bool executed = false;
    auto builder = parser.registerCommand("many_vals");
    
    // 20个带参数的短选项
    for (int i = 0; i < 20; ++i) {
        char c = 'a' + i;
        std::string argName = "-" + std::string(1, c);
        builder.argument<int>(argName);
    }
    
    builder.execute([&executed](CommandArgument &args) -> bool {
        for (int i = 0; i < 20; ++i) {
            char c = 'a' + i;
            std::string argName = "-" + std::string(1, c);
            EXPECT_TRUE(args.has(argName));
            EXPECT_EQ(args.get<int>(argName), i * 100);
        }
        executed = true;
        return true;
    });

    // 每个选项独立指定（不能连写，因为每个都要参数）
    std::string cmd = "many_vals";
    for (int i = 0; i < 20; ++i) {
        char c = 'a' + i;
        cmd += " -" + std::string(1, c) + " " + std::to_string(i * 100);
    }
    
    EXPECT_TRUE(parser.parse(cmd));
    EXPECT_TRUE(executed);
}

// ============================================================================
// 压力测试：混合标志和带参数选项（复杂场景）
// ============================================================================

TEST_F(StressTest, ComplexMixedFlagsAndValues)
{
    bool executed = false;
    parser.registerCommand("complex")
        .flag("-a")
        .flag("-b")
        .argument<int>("-c")
        .flag("-d")
        .flag("-e")
        .argument<std::string>("-f")
        .flag("-g")
        .argument<int>("-h")
        .flag("-i")
        .flag("-j")
        .flag("-k")
        .argument<std::string>("-l")
        .flag("-m")
        .execute([&executed](CommandArgument &args) -> bool {
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_TRUE(args.has("-c"));
            EXPECT_EQ(args.get<int>("-c"), 42);
            EXPECT_TRUE(args.has("-d"));
            EXPECT_TRUE(args.has("-e"));
            EXPECT_TRUE(args.has("-f"));
            EXPECT_EQ(args.get<std::string>("-f"), "hello");
            EXPECT_TRUE(args.has("-g"));
            EXPECT_TRUE(args.has("-h"));
            EXPECT_EQ(args.get<int>("-h"), 100);
            EXPECT_TRUE(args.has("-i"));
            EXPECT_TRUE(args.has("-j"));
            EXPECT_TRUE(args.has("-k"));
            EXPECT_TRUE(args.has("-l"));
            EXPECT_EQ(args.get<std::string>("-l"), "world");
            EXPECT_TRUE(args.has("-m"));
            executed = true;
            return true;
        });

    // 合理的组合：带参数选项使用追加值或空格分隔
    EXPECT_TRUE(parser.parse("complex -abc42 -defhello -gh100 -ijklworld -m"));
    EXPECT_TRUE(parser.parse("complex -ab -c42 -de -fhello -g -h100 -ijk -lworld -m"));
    EXPECT_TRUE(parser.parse("complex -a -b -c 42 -d -e -f hello -g -h 100 -i -j -k -l world -m"));
}

// ============================================================================
// 压力测试：最多标志数量（全部是标志，没有参数）
// ============================================================================

TEST_F(StressTest, MaximumFlagsOnly)
{
    bool executed = false;
    auto builder = parser.registerCommand("max_flags");
    
    std::string allFlags;
    // 注册 52 个标志（a-z + A-Z）
    for (int i = 0; i < 52; ++i) {
        char c = (i < 26) ? ('a' + i) : ('A' + i - 26);
        std::string flagName = "-" + std::string(1, c);
        builder.flag(flagName);
        allFlags += c;
    }
    
    builder.execute([&executed, &allFlags](CommandArgument &args) -> bool {
        for (char c : allFlags) {
            std::string flagName = "-" + std::string(1, c);
            EXPECT_TRUE(args.has(flagName));
        }
        executed = true;
        return true;
    });

    // 一次性展开所有标志（因为都是标志，没有需要参数的）
    std::string cmd = "max_flags -" + allFlags;
    EXPECT_TRUE(parser.parse(cmd));
    EXPECT_TRUE(executed);
}

// ============================================================================
// 压力测试：重复解析大量命令
// ============================================================================

TEST_F(StressTest, RepeatedParsingStress)
{
    bool executed = false;
    parser.registerCommand("repeat")
        .argument<int>("-n")
        .argument<std::string>("-s")
        .execute([&executed](CommandArgument &args) -> bool {
            EXPECT_TRUE(args.has("-n"));
            EXPECT_TRUE(args.has("-s"));
            executed = true;
            return true;
        });

    // 连续解析 1000 次
    for (int i = 0; i < 1000; ++i) {
        executed = false;
        std::string cmd = "repeat -n" + std::to_string(i) + " -stest_" + std::to_string(i);
        EXPECT_TRUE(parser.parse(cmd));
        EXPECT_TRUE(executed);
    }
}

// ============================================================================
// 压力测试：长选项和短选项混合
// ============================================================================

TEST_F(StressTest, MixedLongShortStress)
{
    bool executed = false;
    parser.registerCommand("mix_stress")
        .flag("-a")
        .flag("--flag-a")
        .argument<int>("-b")
        .argument<int>("--flag-b")
        .flag("-c")
        .flag("--flag-c")
        .argument<std::string>("-d")
        .argument<std::string>("--flag-d")
        .flag("-e")
        .flag("--flag-e")
        .argument<double>("-f")
        .argument<double>("--flag-f")
        .execute([&executed](CommandArgument &args) -> bool {
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("--flag-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_EQ(args.get<int>("-b"), 10);
            EXPECT_TRUE(args.has("--flag-b"));
            EXPECT_EQ(args.get<int>("--flag-b"), 20);
            EXPECT_TRUE(args.has("-c"));
            EXPECT_TRUE(args.has("--flag-c"));
            EXPECT_TRUE(args.has("-d"));
            EXPECT_EQ(args.get<std::string>("-d"), "short");
            EXPECT_TRUE(args.has("--flag-d"));
            EXPECT_EQ(args.get<std::string>("--flag-d"), "long");
            EXPECT_TRUE(args.has("-e"));
            EXPECT_TRUE(args.has("--flag-e"));
            EXPECT_TRUE(args.has("-f"));
            EXPECT_DOUBLE_EQ(args.get<double>("-f"), 1.1);
            EXPECT_TRUE(args.has("--flag-f"));
            EXPECT_DOUBLE_EQ(args.get<double>("--flag-f"), 2.2);
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("mix_stress -a --flag-a -b10 --flag-b 20 -c --flag-c -dshort --flag-d long -e --flag-e -f1.1 --flag-f 2.2"));
}

// ============================================================================
// 压力测试：大量命令别名
// ============================================================================

TEST_F(StressTest, ManyAliases)
{
    parser.registerCommand("base_cmd")
        .argument<std::string>("-n")
        .execute([](CommandArgument &args) -> bool {
            EXPECT_EQ(args.get<std::string>("-n"), "test");
            return true;
        });

    // 注册 100 个别名
    for (int i = 0; i < 100; ++i) {
        std::string alias = "a" + std::to_string(i);
        EXPECT_NO_THROW({
            parser.registerAlias(alias, "base_cmd");
        });
    }

    // 测试所有别名
    for (int i = 0; i < 100; ++i) {
        std::string alias = "a" + std::to_string(i);
        std::string cmd = alias + " -ntest";
        EXPECT_TRUE(parser.parse(cmd));
    }
}

// ============================================================================
// 压力测试：超长命令行字符串
// ============================================================================

TEST_F(StressTest, VeryLongCommandLine)
{
    bool executed = false;
    std::string longString(100000, 'x');  // 100KB 字符串
    parser.registerCommand("long_arg")
        .argument<std::string>("-s")
        .execute([&executed, &longString](CommandArgument &args) -> bool {
            EXPECT_EQ(args.get<std::string>("-s"), longString);
            executed = true;
            return true;
        });

    std::string cmd = "long_arg -s" + longString;
    EXPECT_TRUE(parser.parse(cmd));
    EXPECT_TRUE(executed);
}

// ============================================================================
// 压力测试：位置参数和短选项混合
// ============================================================================

TEST_F(StressTest, PositionalsWithShortOptions)
{
    bool executed = false;
    parser.registerCommand("pos_stress")
        .flag("-a")
        .flag("-b")
        .argument<int>("-c")
        .flag("-d")
        .argument<std::string>("-e")
        .positional<std::string>("file1")
        .positional<std::string>("num1")
        .positionalOptional<std::string>("file2")
        .execute([&executed](CommandArgument &args) -> bool {
            EXPECT_TRUE(args.has("-a"));
            EXPECT_TRUE(args.has("-b"));
            EXPECT_TRUE(args.has("-c"));
            EXPECT_EQ(args.get<int>("-c"), 42);
            EXPECT_TRUE(args.has("-d"));
            EXPECT_TRUE(args.has("-e"));
            EXPECT_EQ(args.get<std::string>("-e"), "hello");
            EXPECT_EQ(args.getPositional<std::string>(0), "input.txt");
            EXPECT_EQ(args.getPositional<std::string>(1), "123");
            EXPECT_EQ(args.positionalCount(), 2);
            executed = true;
            return true;
        });

    EXPECT_TRUE(parser.parse("pos_stress -abc42 -dehello input.txt 123"));
    EXPECT_TRUE(parser.parse("pos_stress input.txt -abc42 -d -ehello 123"));
    EXPECT_TRUE(parser.parse("pos_stress -abc42 input.txt -dehello 123"));
}

// ============================================================================
// 压力测试：特殊字符和 Unicode
// ============================================================================

TEST_F(StressTest, SpecialCharactersAndUnicode)
{
    bool executed = false;
    std::string specialStr = "!@#$%^&*()_+-=[]{}|;:,.<>?/`~";
    std::string unicodeStr = "你好世界 🌍 こんにちは 안녕하세요";
    
    parser.registerCommand("special_unicode")
        .argument<std::string>("-s")
        .argument<std::string>("-u")
        .execute([&executed, &specialStr, &unicodeStr](CommandArgument &args) -> bool {
            EXPECT_EQ(args.get<std::string>("-s"), specialStr);
            EXPECT_EQ(args.get<std::string>("-u"), unicodeStr);
            executed = true;
            return true;
        });

    // 使用追加值形式，避免引号转义问题
    std::string cmd = "special_unicode -s" + specialStr + " -u \"" + unicodeStr + "\"";
    EXPECT_TRUE(parser.parse(cmd));
    EXPECT_TRUE(executed);
}

// ============================================================================
// Main
// ============================================================================

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
