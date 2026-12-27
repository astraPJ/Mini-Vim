/*
Types.hpp
这里放各模块共用的简单类型
注意字符下标和显示列不是一回事,一个Tab在Buffer中只有一个字符,在屏幕上可能占多列.
*/
#ifndef MINIVIM_TYPES_HPP
#define MINIVIM_TYPES_HPP

#include <cstddef>

namespace sjtu {

struct Position {
    //Buffer中的行号和字符下标;插入模式的column_可以等于该行长度
    size_t row_{0};
    size_t column_{0};
};

struct ScreenSize {
    //终端的总行数和总列数,包括底部用于显示命令或提示的那一行
    size_t rows_{0};
    size_t columns_{0};
};

struct Viewport {
    //top_是顶部可见的Buffer行号,left_是左侧可见的显示列
    //rows_和columns_是正文区域的高度和宽度,不包含底部提示行
    size_t top_{0};
    size_t left_{0};
    size_t rows_{1};
    size_t columns_{1};
};

//分别表示普通模式、插入模式和冒号命令行模式
enum class Mode {
    Normal,
    Insert,
    CommandLine,
};

//本项目计分时使用的 count 上限;它只是课程规定的安全上限,不是 Vim 的内部上限.
constexpr size_t COUNT_MAX = 1000000;
using Count = size_t;

//Normal 模式中目前已经接入的移动命令.
enum class Motion {
    Left,
    Down,
    Up,
    Right,
    FirstColumn,     // 0
    FirstNonBlank,   // ^
    LineEnd,         // $
    GotoFirstLine,   // gg: 无 count 到首行;有 count 到第 count 行
    GotoLastLine,    // G: 无 count 到末行;有 count 到第 count 行
    WordForward,     // w
    WordEnd,         // e
    WordBackward,    // b
    WordEndBackward, // ge
    BigWordForward,     // W
    BigWordEnd,         // E
    BigWordBackward,    // B
    BigWordEndBackward, // gE
};

} // namespace sjtu

#endif // MINIVIM_TYPES_HPP
