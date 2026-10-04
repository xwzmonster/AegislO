// Declare resource management classes
#ifndef AEGISIO_LAB_UNIQUE_FD_H
#define AEGISIO_LAB_UNIQUE_FD_H

#include<iostream>
#include<utility>

class UniqueFd {
public:
    explicit UniqueFd(int fd = -1) noexcept;
    ~UniqueFd() noexcept;

    UniqueFd(const UniqueFd&) = delete; // 禁止拷贝构造
    UniqueFd& operator=(const UniqueFd&) = delete; // 禁止拷贝复制

    UniqueFd(UniqueFd&& other) noexcept; // 移动构造, 把另一个 UniqueFd 持有的 fd 所有权抢过来, 然后让原对象不再持有这个 fd
    UniqueFd& operator=(UniqueFd&& other) noexcept; // 移动赋值

    int get() const noexcept; // 返回当前保存的编号 
    bool valid() const noexcept; // 返回当前是否管理有效编号

private:
    int fd_;
};

#endif

