#include "Command.hpp"

namespace sjtu {

void NormalModeParser::AppendCountDigit(std::size_t digit) {
    //先判断再乘,避免放大 count 时无符号整数回绕.达到上限后继续消费数字,
    //但不再改变 count_,也不能把多出来的数字解释成下一条命令.
    if (!count_.has_value()) {
        count_ = static_cast<Count>(digit);
        return;
    }
    if (*count_ > (COUNT_MAX - digit) / 10) {
        count_ = static_cast<Count>(COUNT_MAX);
    } else {
        count_ = static_cast<Count>(*count_ * 10 + digit);
    }
}

EditorAction NormalModeParser::Feed(KeyEvent key) {
    if (key.code_ == KeyCode::Escape) {
        //Esc 也会取消尚未完成的数字前缀和 g 前缀,Normal 下没有其他动作.
        pending_g_ = false;
        count_.reset();
        return {};
    }

    if (pending_g_) {
        //第一个 g 已经消费,第二个键不再按独立的 Normal 命令解释.
        pending_g_ = false;
        if (key.code_ == KeyCode::Character) {
            switch (key.value_) {
            case 'g':
                return ConsumeMotion(Motion::GotoFirstLine);
            case 'e':
                return ConsumeMotion(Motion::WordEndBackward);
            case 'E':
                return ConsumeMotion(Motion::BigWordEndBackward);
            default:
                break;
            }
        }
        //g 后面接了不支持的前缀:取消整条命令并丢弃这个键,不能让它变成新命令.
        count_.reset();
        return {};
    }

    if (key.code_ == KeyCode::Character) {
        const char value = key.value_;

        if (value >= '0' && value <= '9') {
            //还没有输入 count 时,0 是"移到第一列"这条 motion,不属于 count.
            //已经开始输入 count 后,0 才按普通十进制数字追加(例如 10、20).
            if (value == '0' && !count_.has_value()) {
                return ConsumeMotion(Motion::FirstColumn);
            }
            AppendCountDigit(static_cast<std::size_t>(value - '0'));
            return {};
        }

        switch (value) {
        case 'h':
            return ConsumeMotion(Motion::Left);
        case 'j':
            return ConsumeMotion(Motion::Down);
        case 'k':
            return ConsumeMotion(Motion::Up);
        case 'l':
            return ConsumeMotion(Motion::Right);
        case '^':
            return ConsumeMotion(Motion::FirstNonBlank);
        case '$':
            return ConsumeMotion(Motion::LineEnd);
        case 'G':
            return ConsumeMotion(Motion::GotoLastLine);
        case 'g':
            //g 本身不是完整动作,先保留 count 并等待第二个键.
            pending_g_ = true;
            return {};
        case 'w':
            return ConsumeMotion(Motion::WordForward);
        case 'e':
            return ConsumeMotion(Motion::WordEnd);
        case 'b':
            return ConsumeMotion(Motion::WordBackward);
        case 'W':
            return ConsumeMotion(Motion::BigWordForward);
        case 'E':
            return ConsumeMotion(Motion::BigWordEnd);
        case 'B':
            return ConsumeMotion(Motion::BigWordBackward);
        //进入 Insert 模式的两种方式:i在字符前,a在字符后
        case 'i':
            return ConsumeCommand(ActionKind::InsertBefore);
        case 'a':
            return ConsumeCommand(ActionKind::InsertAfter);
        //冒号进入 Command-line 模式
        case ':':
            return ConsumeCommand(ActionKind::EnterCommandLine);
        default:
            break;
        }

        //未绑定的字符会取消尚未完成的 count.
        count_.reset();
        return {};
    }

    //方向键是 Basic 已有的 hjkl 别名,同样支持已经输入的 count.
    switch (key.code_) {
    case KeyCode::ArrowLeft:
        return ConsumeMotion(Motion::Left);
    case KeyCode::ArrowRight:
        return ConsumeMotion(Motion::Right);
    case KeyCode::ArrowUp:
        return ConsumeMotion(Motion::Up);
    case KeyCode::ArrowDown:
        return ConsumeMotion(Motion::Down);
    default:
        count_.reset();
        return {};
    }
}

EditorAction NormalModeParser::ConsumeMotion(Motion motion) {
    EditorAction action = GenerateMotion(motion, count_);
    count_.reset();
    return action;
}

EditorAction NormalModeParser::ConsumeCommand(ActionKind kind) {
    EditorAction action = GenerateCommand(kind, count_);
    count_.reset();
    return action;
}

EditorAction NormalModeParser::GenerateMotion(Motion motion, std::optional<Count> count) {
    return {ActionKind::Move, motion, count};
}

EditorAction NormalModeParser::GenerateCommand(ActionKind kind, std::optional<Count> count) {
    return {kind, std::nullopt, count};
}

} // namespace sjtu
