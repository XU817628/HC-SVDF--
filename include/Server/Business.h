/*
    业务模块抽象层（服务端）

    设计目的：
    1) CServer（主进程）只负责“接入”与“调度”：监听、accept、新连接分发；
    2) 业务子进程负责“具体业务”：通信、协议解析、业务逻辑、数据库、报警等；
    3) 通过 CBusiness 抽象，把“服务器骨架”与“业务实现”解耦，方便你在面试讲清楚边界：
       - Reactor（epoll） + 线程池是骨架
       - 业务逻辑（心跳/振动/诊断/报警）是插件

    技术点：
    - 使用 C++ 模板 + std::bind 实现“函数对象回调”封装
    - 主/子进程通过 socketpair + sendmsg/recvmsg(SCM_RIGHTS) 传递已 accept 的 fd
*/

#pragma once

#include "function.h"
#include "Socket.h"
#include "process.h"
#include "Logger.h"
#include <cerrno>
#include <cstring>

// 错误处理（统一日志 + 返回）
#define ERR_RETURN(ret, err)                                             \
    if ((ret) != 0)                                                      \
    {                                                                    \
        TRACEE("ret=%d errno=%d msg=[%s]", (ret), errno, strerror(errno)); \
        return (err);                                                    \
    }

#define WARN_CONTINUE(ret)                                               \
    if ((ret) != 0)                                                      \
    {                                                                    \
        TRACEW("ret=%d errno=%d msg=[%s]", (ret), errno, strerror(errno)); \
        continue;                                                        \
    }

// 函数对象：连接回调（pClient）
template <typename _FUNCTION_, typename... _ARGS_>
class CConnectedFunction : public CFunctionBase
{
public:
    CConnectedFunction(_FUNCTION_ func, _ARGS_... args)
        : m_binder(std::forward<_FUNCTION_>(func), std::forward<_ARGS_>(args)...)
    {
    }

    virtual ~CConnectedFunction() {}

    virtual int operator()(CSocketBase *pClient) override
    {
        return m_binder(pClient);
    }

private:
    typename std::_Bindres_helper<int, _FUNCTION_, _ARGS_...>::type m_binder;
};

// 函数对象：通信回调（pClient + data）
template <typename _FUNCTION_, typename... _ARGS_>
class CRecvFunction : public CFunctionBase
{
public:
    CRecvFunction(_FUNCTION_ func, _ARGS_... args)
        : m_binder(std::forward<_FUNCTION_>(func), std::forward<_ARGS_>(args)...)
    {
    }

    virtual ~CRecvFunction() {}

    virtual int operator()(CSocketBase *pClient, const Buffer &data) override
    {
        return m_binder(pClient, data);
    }

private:
    typename std::_Bindres_helper<int, _FUNCTION_, _ARGS_...>::type m_binder;
};

// 业务类抽象类：由具体业务实现“子进程入口”
class CBusiness
{
public:
    CBusiness()
        : m_connectedCallback(NULL),
          m_recvCallback(NULL)
    {
    }

    virtual ~CBusiness()
    {
        if (m_connectedCallback)
        {
            delete m_connectedCallback;
            m_connectedCallback = NULL;
        }
        if (m_recvCallback)
        {
            delete m_recvCallback;
            m_recvCallback = NULL;
        }
    }

    // 业务处理子进程入口（由 CProcess 调用）
    virtual int BusinessProcess(CProcess *proc) = 0;

    // 注册连接回调
    template <typename _FUNCTION_, typename... _ARGS_>
    int setConnectCallback(_FUNCTION_ func, _ARGS_... args)
    {
        m_connectedCallback = new CConnectedFunction<_FUNCTION_, _ARGS_...>(func, args...);
        return (m_connectedCallback == NULL) ? -1 : 0;
    }

    // 注册通信回调
    template <typename _FUNCTION_, typename... _ARGS_>
    int setRecvCallback(_FUNCTION_ func, _ARGS_... args)
    {
        m_recvCallback = new CRecvFunction<_FUNCTION_, _ARGS_...>(func, args...);
        return (m_recvCallback == NULL) ? -1 : 0;
    }

protected:
    CFunctionBase *m_connectedCallback;
    CFunctionBase *m_recvCallback;
};

