/*
Window.hpp
Window保存光标位置和正文的可见区域,根据Buffer的行数和行长限制移动范围.
移动只改变光标和视口,文件内容的修改由Buffer完成.
*/
#ifndef MINIVIM_WINDOW_HPP
#define MINIVIM_WINDOW_HPP

#include "Buffer.hpp"
#include "Types.hpp"

#include <optional>

namespace sjtu {

//SetCursor 默认沿用 Basic 的行为:定位后把 curswant 更新为落点的实际显示列.
//Advanced 中有些命令需要在定位后保留原 curswant,以后可以直接选择 Preserve.
enum class CurswantPolicy {
    UpdateToActualColumn,
    Preserve,
};

class Window {

public:
    void Resize(ScreenSize terminal_size);

    void ApplyMotion(const Buffer& buffer, Motion motion, std::optional<Count> count = std::nullopt);

    void EnsureCursorVisible(const Buffer& buffer);

    //allow_line_end为true时允许停在最后一个字符之后,供插入模式使用
    void SetCursor(const Buffer& buffer, Position position, bool allow_line_end,
                   CurswantPolicy curswant_policy = CurswantPolicy::UpdateToActualColumn);
    const Position& GetCursor() const ;
    const Viewport& GetViewport() const ;

private:
    void MoveLeft(const Buffer& buffer, size_t count);
    void MoveRight(const Buffer& buffer, size_t count);
    void MoveUp(const Buffer& buffer, size_t count);
    void MoveDown(const Buffer& buffer, size_t count);
    void MoveToFirstColumn(const Buffer& buffer);
    void MoveToFirstNonBlank(const Buffer& buffer);
    void MoveToLineEnd(const Buffer& buffer, std::size_t count);
    void MoveToLine(const Buffer& buffer, std::optional<Count> count, bool default_to_last_line);

    Position cursor_{}; //Buffer中的光标位置
    Viewport viewport_{}; //正文可见区域及其滚动偏移
    size_t desired_column_{0}; //上下移动时希望保持的显示列,经过短行时也保留这个目标
};

} // namespace sjtu

#endif // MINIVIM_WINDOW_HPP
