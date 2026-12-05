// ============================================================================
// Example 4: Custom Type Conversion
// ============================================================================
//
// CmdParser v2 stores argument values in std::any. Register a converter for
// your own type and it works everywhere a built-in type does: .argument<T>(),
// .positional<T>(), .defaultValue() and args.get<T>().
//
// ============================================================================
#include "cmdparser.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace cmdparser;

struct Point { int x, y; };

// 命令行格式 "(x,y)" -> Point
static Point parsePoint(const std::string& str) {
    int x = 0, y = 0;
    char open = 0, comma = 0, close = 0;
    std::stringstream ss(str);
    if (!(ss >> open >> x >> comma >> y >> close) ||
        open != '(' || comma != ',' || close != ')') {
        throw std::invalid_argument("Invalid point format. Use (x,y)");
    }
    return Point{x, y};
}

// Point -> "(x,y)"，用于 toString()/dump()/defaultValue()
static std::string pointToString(const Point& p) {
    return "(" + std::to_string(p.x) + "," + std::to_string(p.y) + ")";
}

int main(int argc, char* argv[]) {
    // 注册需在 parse() 之前完成；第二个参数（stringify）可省略，
    // 默认使用 operator<<，不可流输出时输出 "<type>"。
    cmdparser::registerConverter<Point>(parsePoint, pointToString);

    CommandParser parser("custom");
    parser.registerCommand("draw")
        .argument<Point>("--point")
        .argumentOptional<Point>("--origin").defaultValue(Point{0, 0})
        .execute([](CommandArgument& args) -> bool {
            Point p = args.get<Point>("--point");
            Point origin = args.get<Point>("--origin");
            std::cout << "Point: " << pointToString(p)
                      << " Origin: " << pointToString(origin) << std::endl;
            return true;
        });

    try {
        return parser.parse(argc, argv) ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        std::cerr << parser.getHelp() << std::endl;
        return 1;
    }
}
