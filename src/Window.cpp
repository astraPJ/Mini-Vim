#include "Window.hpp"
#include "TextLayout.hpp"

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

namespace sjtu {

namespace {

//curswant 的"极大值":表示想停在行尾.它只影响目标列的选择,不是实际光标列.
constexpr std::size_t kCurswantInfinity = std::numeric_limits<std::size_t>::max();

//Normal模式的光标必须落在字符上:非空行最大下标是size()-1,空行只有第0列
std::size_t MaxNormalColumn(const std::string& line) {
    return line.empty() ? 0 : line.size() - 1;
}

//避免count大于当前列时无符号减法回绕
std::size_t SaturatingSub(std::size_t value, std::size_t count) {
    return (count >= value) ? 0 : value - count;
}

bool IsBlank(char value) {
    //本项目只考察可打印 ASCII;把 Tab 当空白是合理的扩展,但不计分.
    return value == ' ' || value == '\t';
}

std::size_t FirstNonBlankColumn(const std::string& line, bool tab_is_blank) {
    if (line.empty()) {
        return 0;
    }
    for (std::size_t column = 0; column < line.size(); ++column) {
        const char value = line[column];
        if (value == ' ' || (tab_is_blank && value == '\t')) {
            continue;
        }
        return column;
    }
    //整行都是空白时停在最后一个字符上.
    return line.size() - 1;
}

//small word 区分字母数字下划线和"其他非空白";big WORD 把所有非空白看成同一类.0：空白1：字母、数字、下划线2：其他非空白字符
int WordCharClass(char value, bool big_word) {
    if (IsBlank(value)) {
        return 0;
    }
    if (big_word) {
        return 1;
    }
    const bool word_char =
        (value >= 'a' && value <= 'z') ||
        (value >= 'A' && value <= 'Z') ||
        (value >= '0' && value <= '9') ||
        value == '_';
    return word_char ? 1 : 2;
}

//收集一次 word motion 可以落在的所有位置.
//want_end=false 收集每个 word 的开头;want_end=true 收集结尾.
//空行是特殊情况:w/b/ge 都把它当成一个位置在 0 的 word;e 会跳过空行.
std::vector<Position> CollectWordTargets(const Buffer& buffer, bool big_word,
                                         bool want_end, bool include_empty_lines) {
    std::vector<Position> targets;
    const std::size_t line_count = buffer.GetLineCount();
    for (std::size_t row = 0; row < line_count; ++row) {
        const std::string& line = buffer.GetLineAt(row);
        if (line.empty()) {
            if (include_empty_lines) {
                targets.push_back(Position{row, 0});
            }
            continue;
        }

        std::size_t index = 0;
        while (index < line.size()) {
            const int char_class = WordCharClass(line[index], big_word);
            if (char_class == 0) {
                ++index;
                continue;
            }

            const std::size_t begin = index;
            do {
                ++index;
            } while (index < line.size() &&
                     WordCharClass(line[index], big_word) == char_class);

            targets.push_back(Position{row, want_end ? index - 1 : begin});
        }
        //只含空格(或 Tab)的非空行不产生任何 word,因此不会生成 target.
    }
    return targets;
}

struct PositionLess {
    bool operator()(const Position& left, const Position& right) const {
        return left.row_ < right.row_ ||
               (left.row_ == right.row_ && left.column_ < right.column_);
    }
};

//按文本顺序找到前/后第 count 个 word 的边界;不存在时返回规范规定的首尾回落位置.
Position FindWordTarget(const Buffer& buffer, Position from, Motion motion, std::size_t count) {
    bool big_word = false;
    bool want_end = false;
    bool forward = false;
    bool include_empty_lines = true;
    switch (motion) {
    case Motion::WordForward:
        forward = true;
        break;
    case Motion::WordEnd:
        forward = true;
        want_end = true;
        include_empty_lines = false;
        break;
    case Motion::WordBackward:
        break;
    case Motion::WordEndBackward:
        want_end = true;
        break;
    case Motion::BigWordForward:
        big_word = true;
        forward = true;
        break;
    case Motion::BigWordEnd:
        big_word = true;
        forward = true;
        want_end = true;
        include_empty_lines = false;
        break;
    case Motion::BigWordBackward:
        big_word = true;
        break;
    case Motion::BigWordEndBackward:
        big_word = true;
        want_end = true;
        break;
    default:
        return from;
    }

    if (buffer.GetLineCount() == 0) {
        return from;
    }

    const std::vector<Position> targets =
        CollectWordTargets(buffer, big_word, want_end, include_empty_lines);
    const std::size_t steps = std::max<std::size_t>(count, 1);

    if (forward) {
        //严格向后找,因此停在 word 开头时不会把当前这个开头再算一次.
        const auto next = std::upper_bound(targets.begin(), targets.end(), from, PositionLess{});
        if (next != targets.end()) {
            const std::size_t available = static_cast<std::size_t>(targets.end() - next);
            if (steps <= available) {
                return *(next + static_cast<std::ptrdiff_t>(steps - 1));
            }
        }
        const std::size_t last_row = buffer.GetLineCount() - 1;
        return Position{last_row, MaxNormalColumn(buffer.GetLineAt(last_row))};
    }

    //严格向前找,因此停在 word 开头时 b 会去上一个 word,而不是原地不动.
    const auto current = std::lower_bound(targets.begin(), targets.end(), from, PositionLess{});
    const std::size_t available = static_cast<std::size_t>(current - targets.begin());
    if (steps <= available) {
        return *(current - static_cast<std::ptrdiff_t>(steps));
    }
    return Position{0, 0};
}

}

void Window::Resize(ScreenSize terminal_size) {
    //底部留一行给命令或提示,其余作为正文区域;正文行数和列数都至少取1
    //修改视口即可
    if (terminal_size.rows_ <= 1) {
        viewport_.rows_ = 1;
    } 
    else {
        viewport_.rows_ = terminal_size.rows_ - 1;
    }

    viewport_.columns_ = (terminal_size.columns_ > 0) ? terminal_size.columns_ : 1;
}

void Window::ApplyMotion(const Buffer& buffer, Motion motion, std::optional<Count> count) {
    //1. 根据命令调用对应的移动函数,并把已经解析好的 count 交给它
    //2. 将行列限制在Normal模式的合法范围内(Buffer应始终至少有一行)
    //3. 调整视口,让移动后的光标可见(EnsureCursorVisible)
    const std::size_t steps = std::max<std::size_t>(count.value_or(1), 1);
    switch (motion) {
    case Motion::Left:
        MoveLeft(buffer, steps);
        break;
    case Motion::Right:
        MoveRight(buffer, steps);
        break;
    case Motion::Up:
        MoveUp(buffer, steps);
        break;
    case Motion::Down:
        MoveDown(buffer, steps);
        break;
    case Motion::FirstColumn:
        //0 不接受 count;即使已经在第一列,也要把 curswant 置为行首.
        MoveToFirstColumn(buffer);
        break;
    case Motion::FirstNonBlank:
        //^ 的 count 等价于不带 count(忽略前缀),即使已在目标字符也重设 curswant.
        MoveToFirstNonBlank(buffer);
        break;
    case Motion::LineEnd:
        MoveToLineEnd(buffer, steps);
        break;
    case Motion::GotoFirstLine:
        MoveToLine(buffer, count, false);
        break;
    case Motion::GotoLastLine:
        MoveToLine(buffer, count, true);
        break;
    case Motion::WordForward:
    case Motion::WordEnd:
    case Motion::WordBackward:
    case Motion::WordEndBackward:
    case Motion::BigWordForward:
    case Motion::BigWordEnd:
    case Motion::BigWordBackward:
    case Motion::BigWordEndBackward:
        //word motion 完成后,curswant 总是更新为最终落点的实际显示列.
        cursor_ = FindWordTarget(buffer, cursor_, motion, steps);
        desired_column_ =
            BufferColumnToRenderColumn(buffer.GetLineAt(cursor_.row_), cursor_.column_);
        break;
    }

    EnsureCursorVisible(buffer);
}

void Window::EnsureCursorVisible(const Buffer& buffer) {
    //1. 光标高于或低于可见区域时,调整top_,使光标刚好进入区域
    //2. 把光标的字符下标换算成显示列,再用相同思路调整left_
    const std::size_t line_count = buffer.GetLineCount();
    const std::size_t vrows = viewport_.rows_    == 0 ? 1 : viewport_.rows_;
    const std::size_t vcols = viewport_.columns_ == 0 ? 1 : viewport_.columns_;

    if (line_count == 0) {
        viewport_.top_ = 0;
    } else {
        if (cursor_.row_ < viewport_.top_) {
            viewport_.top_ = cursor_.row_;
        } else if (cursor_.row_ >= viewport_.top_ + vrows) {
            viewport_.top_ = cursor_.row_ - vrows + 1;
        }

        if (viewport_.top_ >= line_count) {
            viewport_.top_ = line_count - 1;
        }
    }

    if (cursor_.row_ >= line_count) {
        return;   
    }

    const std::string& line = buffer.GetLineAt(cursor_.row_);
    const std::size_t buffer_column = std::min(cursor_.column_, line.size());
    const std::size_t cursor_col =
        BufferColumnToRenderColumn(line, buffer_column);

    if (cursor_col < viewport_.left_) {
        viewport_.left_ = cursor_col;
    } else if (cursor_col >= viewport_.left_ + vcols) {
        viewport_.left_ = cursor_col - vcols + 1;
    }
}

const Position& Window::GetCursor() const {
    //返回当前光标位置的只读引用
    return cursor_;
}

const Viewport& Window::GetViewport() const {
    //返回当前可见区域的只读引用,供Renderer绘制
    return viewport_;
}


void Window::SetCursor(const Buffer& buffer, Position position, bool allow_line_end,
                       CurswantPolicy curswant_policy) {
    //1. 先限制行号,再根据该行长度和allow_line_end限制列号
    //2. 用新位置更新上下移动时的目标显示列
    //3. 调整视口,保证光标可见
    const std::size_t line_count = buffer.GetLineCount();

    if (line_count == 0) {
        cursor_ = Position{};
        if (curswant_policy == CurswantPolicy::UpdateToActualColumn) {
            desired_column_ = 0;
        }
        EnsureCursorVisible(buffer);
        return;
    }

    cursor_.row_ = std::min(position.row_, line_count - 1);
    const std::string& line = buffer.GetLineAt(cursor_.row_);

    //Normal模式只能停在字符上,Insert模式还允许停在行末字符之后
    const std::size_t max_column =
        allow_line_end ? line.size() : MaxNormalColumn(line);
    cursor_.column_ = std::min(position.column_, max_column);

    if (curswant_policy == CurswantPolicy::UpdateToActualColumn) {
        desired_column_ = BufferColumnToRenderColumn(line, cursor_.column_);
    }
    EnsureCursorVisible(buffer);
}


void Window::MoveLeft(const Buffer& buffer, std::size_t count) {
    //向左移动count个字符,最多到行首,并更新目标显示列
    if (buffer.GetLineCount() == 0) {
        cursor_ = Position{};
        desired_column_ = 0;
        return;
    }

    cursor_.row_ = std::min(cursor_.row_, buffer.GetLineCount() - 1);
    const std::string& line = buffer.GetLineAt(cursor_.row_);
    const std::size_t buffer_column = std::min(cursor_.column_, line.size());

    const std::size_t target_column = SaturatingSub(buffer_column, count);
    cursor_.column_ = target_column;
    //只有真的产生了水平位移,才把期望列改成落点的显示列.
    //在行首按 h、在空行按 h 时没有移动,必须保留原来的 curswant.
    if (target_column != buffer_column) {
        desired_column_ = BufferColumnToRenderColumn(line, cursor_.column_);
    }
}

void Window::MoveRight(const Buffer& buffer, std::size_t count) {
    //向右移动count个字符,最多到最后一个字符,并更新目标显示列
    if (buffer.GetLineCount() == 0) {
        cursor_ = Position{};
        desired_column_ = 0;
        return;
    }

    cursor_.row_ = std::min(cursor_.row_, buffer.GetLineCount() - 1);
    const std::string& line = buffer.GetLineAt(cursor_.row_);
    const std::size_t max_column = MaxNormalColumn(line);
    const std::size_t buffer_column = std::min(cursor_.column_, max_column);

    //先判断是否已经到达行尾,避免buffer_column + count溢出
    std::size_t target_column = buffer_column;
    if (buffer_column >= max_column) {
        target_column = max_column;
    } else if (count >= max_column - buffer_column) {
        target_column = max_column;
    } else {
        target_column = buffer_column + count;
    }

    cursor_.column_ = target_column;
    //与 MoveLeft 对称:因已在行尾或空行而没有移动时保留原 curswant.
    if (target_column != buffer_column) {
        desired_column_ = BufferColumnToRenderColumn(line, cursor_.column_);
    }
}


void Window::MoveUp(const Buffer& buffer, std::size_t count) {
    //先算目标行,最多到第一行,再将期望的显示列换算成目标行的字符下标
    //经过短行时不要更新desired_screen_column_,这样继续移动到长行时能回到原来的列
    if (buffer.GetLineCount() == 0 || cursor_.row_ == 0) {
        return;
    }

    const std::size_t target_row = SaturatingSub(cursor_.row_, count);
    if (target_row == cursor_.row_) {
        return;
    }

    cursor_.row_ = target_row;
    const std::string& line = buffer.GetLineAt(target_row);
    cursor_.column_ = std::min(RenderColumnToBufferColumn(line, desired_column_),
                              MaxNormalColumn(line));
}

void Window::MoveDown(const Buffer& buffer, std::size_t count) {
    //先算目标行,最多到最后一行,再根据desired_screen_column_寻找目标字符
    //与向上移动一样,保留期望显示列
    const std::size_t line_count = buffer.GetLineCount();
    if (line_count == 0) {
        return;
    }

    const std::size_t last_row = line_count - 1;
    if (cursor_.row_ >= last_row) {
        return;
    }

    const std::size_t target_row =
        (count >= last_row - cursor_.row_) ? last_row : cursor_.row_ + count;
    if (target_row == cursor_.row_) {
        return;
    }

    cursor_.row_ = target_row;
    const std::string& line = buffer.GetLineAt(target_row);
    cursor_.column_ = std::min(RenderColumnToBufferColumn(line, desired_column_),
                              MaxNormalColumn(line));
}

void Window::MoveToFirstColumn(const Buffer& buffer) {
    if (buffer.GetLineCount() == 0) {
        cursor_ = Position{};
        desired_column_ = 0;
        return;
    }

    cursor_.row_ = std::min(cursor_.row_, buffer.GetLineCount() - 1);
    cursor_.column_ = 0;
    //0 即使没有实际位移也要把期望列设为行首.
    desired_column_ = 0;
}

void Window::MoveToFirstNonBlank(const Buffer& buffer) {
    if (buffer.GetLineCount() == 0) {
        cursor_ = Position{};
        desired_column_ = 0;
        return;
    }

    cursor_.row_ = std::min(cursor_.row_, buffer.GetLineCount() - 1);
    const std::string& line = buffer.GetLineAt(cursor_.row_);

    //本课程中本节的"空白"只指 space,Tab 不算空白.
    const std::size_t column = FirstNonBlankColumn(line, false);
    cursor_.column_ = column;
    desired_column_ = BufferColumnToRenderColumn(line, column);
}

void Window::MoveToLineEnd(const Buffer& buffer, std::size_t count) {
    if (buffer.GetLineCount() == 0) {
        cursor_ = Position{};
        desired_column_ = kCurswantInfinity;
        return;
    }

    const std::size_t steps = std::max<std::size_t>(count, 1);
    const std::size_t last_row = buffer.GetLineCount() - 1;
    const std::size_t row = std::min(cursor_.row_, last_row);

    //已在文件末行且 count > 1 时 motion 失败:光标不能动,但 curswant 仍设为极大值.
    if (steps > 1 && row == last_row) {
        desired_column_ = kCurswantInfinity;
        return;
    }

    std::size_t target_row = row;
    if (steps > 1) {
        //[count]$ 是先向下 count-1 行,再把目标行移到行末;不是重复执行 count 次 $.
        const std::size_t remaining = last_row - row;
        target_row = row + std::min(steps - 1, remaining);
    }

    const std::string& line = buffer.GetLineAt(target_row);
    cursor_.row_ = target_row;
    cursor_.column_ = MaxNormalColumn(line);
    desired_column_ = kCurswantInfinity;
}

void Window::MoveToLine(const Buffer& buffer, std::optional<Count> count,
                        bool default_to_last_line) {
    if (buffer.GetLineCount() == 0) {
        cursor_ = Position{};
        desired_column_ = 0;
        return;
    }

    const std::size_t last_row = buffer.GetLineCount() - 1;
    std::size_t target_row = default_to_last_line ? last_row : 0;
    if (count.has_value()) {
        //count 是从 1 开始的行号,不是重复移动的次数;超过总行数时钳到末行.
        const Count requested_line = std::max<Count>(*count, 1);
        target_row = std::min<std::size_t>(
            static_cast<std::size_t>(requested_line - 1), last_row);
    }

    const std::string& line = buffer.GetLineAt(target_row);
    //4.3 对 Tab 有单独特例;gg/G 按通常的非空白定义,空格和 Tab 都要跳过.
    const std::size_t column = FirstNonBlankColumn(line, true);
    cursor_.row_ = target_row;
    cursor_.column_ = column;
    desired_column_ = BufferColumnToRenderColumn(line, column);
}

} // namespace sjtu
