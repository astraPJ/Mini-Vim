/*
Command.hpp
用来将NormalMode下的用户输入转化成Editor可以看懂的EditorAction
*/
#ifndef MINIVIM_COMMAND_HPP
#define MINIVIM_COMMAND_HPP

#include <optional>

#include "Key.hpp"
#include "Types.hpp"


namespace sjtu {

//ActionKind是给NormalMode的用户命令的简单枚举类
enum class ActionKind {
    //这些是Basic部分需要的ActionKind,None是占位符,Move表示包括hjkl在内的移动,后面分别对应i,a,:
    None,
    Move,
    InsertBefore,
    InsertAfter,
    EnterCommandLine,
    //在Advanced部分中你很可能需要添加别的ActionKind
};

//EditorAction是在NormalMode下我们的Editor真正收到的指令,在Editor中会根据传入的Action的不同让各模块做出对应的处理
struct EditorAction {
    ActionKind kind_{ActionKind::None};
    std::optional<Motion> motion_{};//当kind_ = Move时,motion_才有意义,表示要执行的移动命令
    //nullopt 表示没有输入 count,动作按一次执行;有值表示用户显式输入过 count.
    //不要把缺省值预先填成 1:后面的 G、% 等命令需要区分"没有 count"和"1G".
    std::optional<Count> count_{};
    //EditorAction和ActionKind分层设计是为了可扩展性,Basic部分的命令都是单个按键,但在Advanced部分中你会遇到多按键命令的情况,
    //这时候就会遇到按键的pending,比如dw,你可以先构造一个EditorAction存储kind_=Delete,等用户输入motion后令motion=w.
    //以后接入 operator 时还需要在这里携带 operator、是否等待第二个 operator 等状态.
};


class NormalModeParser {
//这个类用来处理用户按键的输入.它现在是有状态的:数字键累积 count,g 需要等待第二个键.
//一个 Feed 可能返回空动作(正在等待命令完成),也可能返回一个完整的 EditorAction.
public:
//把用户传入的新的key喂给parser,从parser生成当前的EditorAction,稍后转给Editor执行
//这是核心接口,适合扩展和沿用
    EditorAction Feed(KeyEvent key);

private:
    //正在输入、尚未交给动作的数字前缀;nullopt 表示目前没有正在累积的 count.
    std::optional<Count> count_{};
    //已经收到第一个 g,正在等待组成 gg、ge 或 gE 的第二个键.
    bool pending_g_{false};

    void AppendCountDigit(std::size_t digit);
    EditorAction ConsumeMotion(Motion motion);
    EditorAction ConsumeCommand(ActionKind kind);

//两个辅助函数,从motion/actionkind直接生成对应editoraction,只对某些简单的情形生效.比如h,我们可以根据motion直接得到editoraction为{ActionKind::Move, Motion::h};
//这两个接口相当局限,在Advanced中你完全可以不管这两个接口,自己创建更方便的函数来辅助Feed函数
    EditorAction GenerateMotion(Motion motion, std::optional<Count> count);
    EditorAction GenerateCommand(ActionKind kind, std::optional<Count> count);

};

} // namespace sjtu

#endif // MINIVIM_COMMAND_HPP
