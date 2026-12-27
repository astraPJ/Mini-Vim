#include "Window.hpp"
#include "TextLayout.hpp"

#include <algorithm>
#include <limits>
#include <string>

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

void Window::ApplyMotion(const Buffer& buffer, Motion motion, std::size_t count) {
    //1. 根据方向调用对应的移动函数,并把已经解析好的 count 交给它
    //2. 将行列限制在Normal模式的合法范围内(Buffer应始终至少有一行)
    //3. 调整视口,让移动后的光标可见(EnsureCursorVisible)
    const std::size_t steps = std::max<std::size_t>(count, 1);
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
    std::size_t column = 0;
    while (column < line.size() && line[column] == ' ') {
        ++column;
    }
    if (column == line.size() && !line.empty()) {
        //整行全为空格时停在最后一个字符上;真正的空行仍停在唯一合法位置 0.
        column = line.size() - 1;
    }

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

} // namespace sjtu
