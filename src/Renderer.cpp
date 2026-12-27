#include "Renderer.hpp"
#include "TextLayout.hpp"

#include <algorithm>
#include <string>

namespace sjtu {

//我们在Render中保留了所有需要用到控制序列的部分逻辑,你不应该修改它们.
//啥是控制序列?它们是嵌入在文本流中的“指令”,告诉终端执行特定操作(比如移动光标、改变文字颜色、清屏或清除行内容).   
namespace {

void AppendClearedLine(std::string& frame, std::string_view contents, std::size_t width, bool newline) {
    //追加不超过width列的显示内容,再用ESC[K清除这一行余下的旧内容
    //需要换行时同时输出回车和换行,因为raw模式关闭了终端的自动输出转换
    //你在生成帧的时候生成每一行都应该调用这个函数
    frame.append(contents.substr(0, width));
    frame += "\x1b[K";
    if (newline) {
        frame += "\r\n";
    }
}

std::string CursorSequence(std::size_t row, std::size_t column) {
    //生成定位光标的ANSI转义序列,这里接收的行列都从1开始
    return "\x1b[" + std::to_string(row) + ';' + std::to_string(column) + 'H';
}

}

std::string Renderer::Render(const Buffer& buffer, const Window& window, const RenderState& state) const {
    //1. 隐藏光标并回到屏幕左上角,开始拼接新的一帧(一帧就是一个长string)
    //2. 按视口逐行取Buffer内容,展开Tab后再横向截取;超出文件的行显示~
    //3. 绘制底部一行,优先显示命令行,其次是提示信息,最后是Insert模式标记
    //4. 根据当前模式计算光标的屏幕位置,追加定位序列并重新显示光标
    //你应该区分我们的Cursor光标(它代表当前用户在修改文件的哪个位置)和终端显示的白色亮条,白色亮条在屏幕中的位置是由光标位置和视口位置计算的
    const Viewport& viewport = window.GetViewport();
    const std::size_t width = std::max<std::size_t>(viewport.columns_, 1);
    const std::size_t height = std::max<std::size_t>(viewport.rows_, 1);
    const std::size_t line_count = buffer.GetLineCount();

    std::string frame;
    frame.reserve((height + 1) * (width + 8));
    frame += "\x1b[?25l";
    frame += "\x1b[H";

    for (std::size_t screen_row = 0; screen_row < height; ++screen_row) {
        //这里是提示2中的部分
        const std::size_t buffer_row = viewport.top_ + screen_row;

        if (buffer_row >= line_count) {
            //文件之外的行用~填充,表示这里是缓冲区末尾之后的空白
            AppendClearedLine(frame, "~", width, true);
            continue;
        }

        //先展开Tab,再按视口的left_横向截取;展开后一个字符正好占一列
        const std::string expanded = ExpandForDisplay(buffer.GetLineAt(buffer_row));
        std::string contents;
        if (viewport.left_ < expanded.size()) {
            contents = expanded.substr(viewport.left_, width);
        }
        AppendClearedLine(frame, contents, width, true);
    }

    std::string bottom;
    //这里是提示3中的部分
    //我们只会在CommandMode的时候检查一下底部的命令内容,在NormalMode不会看底部,所以message你可以随意写
    if (state.mode_ == Mode::CommandLine) {
        bottom = ":" + state.command_;
    } else if (!state.message_.empty()) {
        bottom = state.message_;
    } else if (state.mode_ == Mode::Insert) {
        bottom = "-- INSERT --";
    }
    AppendClearedLine(frame, bottom, width, false);

    std::size_t cursor_row{0};
    std::size_t cursor_column{0};

    //计算cursor_row和cursor_column即可(这里先算成从0开始的屏幕坐标,最后统一加1)
    if (state.mode_ == Mode::CommandLine) {
        //命令行永远画在最后一行,冒号占第0列,光标停在已输入内容的后面
        cursor_row = height;
        cursor_column = std::min<std::size_t>(1 + state.command_.size(), width - 1);
    } else if (line_count > 0) {
        const Position& cursor = window.GetCursor();
        const std::size_t row = std::min(cursor.row_, line_count - 1);
        const std::string& line = buffer.GetLineAt(row);
        const std::size_t buffer_column = std::min(cursor.column_, line.size());

        //字符下标要换算成显示列,Tab之后两者就不再相等
        const std::size_t render_column = BufferColumnToRenderColumn(line, buffer_column);

        cursor_row = (row >= viewport.top_) ? std::min(row - viewport.top_, height - 1) : 0;
        cursor_column = (render_column >= viewport.left_)
            ? std::min(render_column - viewport.left_, width - 1)
            : 0;
    }

    frame += CursorSequence(cursor_row + 1, cursor_column + 1);
    frame += "\x1b[?25h";
    return frame;
}

std::string Renderer::ExpandForDisplay(std::string_view line) {
    //从左到右扫描buffer中一整行的实际内容,并扩展到render应该输出的视图
    //你应该在Render中调用这个函数,并把函数返回的结果按照视口剪切用于Render的某些行
    std::string expanded;
    expanded.reserve(line.size());

    std::size_t column = 0;
    for (const char value : line) {
        if (value == '\t') {
            //Tab补齐到下一个制表位,其余位置用空格填满,这样展开后一字符一列
            const std::size_t next = NextScreenColumn(column, value);
            expanded.append(next - column, ' ');
            column = next;
        } else {
            expanded.push_back(value);
            ++column;
        }
    }

    return expanded;
}
} // namespace sjtu
