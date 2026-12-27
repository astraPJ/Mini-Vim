/*
main.cpp
程序入口,负责处理命令行参数、启动Editor,以及报告运行中向外抛出的异常.
*/
#include "Editor.hpp"

#include <exception>
#include <filesystem>
#include <iostream>

//你不应该修改该文件
int main(int argc, char* argv[]) {//命令行接受参数，argc是参数个数，后面字符串是具体参数，./a.out hello world argc=3
    //1. 检查参数数量,除程序名外最多接受一个文件路径
    //2. 未提供路径时使用空路径,创建Editor并进入主循环
    //3. 捕获异常并输出错误,失败返回1,正常结束返回0
    //Editor是局部对象,离开try作用域时会析构,其中的Terminal也会恢复终端设置
    if (argc > 2) {
        std::cerr << "MiniVim: too many arguments\n";//输出错误流
        return 1;//返回错误信息
    }

    const std::filesystem::path path = argc == 2 ? argv[1] : "";
    try {
        sjtu::Editor editor(path);//path作为参数，去调用 Editor 的构造函数
        editor.Run();
    } catch (const std::exception& error) {//std::exception所有标准异常的基类
        std::cerr << "MiniVim: " << error.what() << '\n';//取出异常自带的错误描述
        return 1;
    }//这是捕获并报告错误的代码，抛出错误在terminal里
    return 0;
}
