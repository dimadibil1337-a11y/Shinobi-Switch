#pragma once

// The recompiled program executes nested host C++ calls on the EE worker.
// libnx/newlib pthread defaults are much smaller than a desktop process's
// stack, so give this thread a fixed, conservative 4 MiB stack. Use pthread
// rather than raw libnx Thread to preserve std::this_thread::get_id() semantics.
#include <pthread.h>
#include <cstddef>
#include <exception>
#include <functional>
#include <system_error>
#include <utility>

class SwitchGameThread
{
public:
    template <typename Runtime, typename Run>
    SwitchGameThread(Runtime &runtime, Run &&run)
        : m_requestStop([&runtime] { runtime.requestStop(); }),
          m_run(std::forward<Run>(run))
    {
        pthread_attr_t attributes;
        int error = pthread_attr_init(&attributes);
        if (error)
            throw std::system_error(error, std::generic_category(), "EE pthread_attr_init");
        error = pthread_attr_setstacksize(&attributes, 4u * 1024u * 1024u);
        if (!error)
            error = pthread_create(&m_thread, &attributes, &entry, this);
        pthread_attr_destroy(&attributes);
        if (error)
            throw std::system_error(error, std::generic_category(), "EE pthread_create (4 MiB stack)");
        m_joinable = true;
    }

    SwitchGameThread(const SwitchGameThread &) = delete;
    SwitchGameThread &operator=(const SwitchGameThread &) = delete;

    ~SwitchGameThread()
    {
        if (m_joinable)
        {
            m_requestStop();
            // An unjoined worker references runtime stack members. Failing to
            // join cannot be recovered safely; do not continue destruction.
            if (pthread_join(m_thread, nullptr))
                std::terminate();
        }
    }

    [[nodiscard]] bool joinable() const noexcept { return m_joinable; }

    void join()
    {
        if (!m_joinable)
            return;
        const int error = pthread_join(m_thread, nullptr);
        if (error)
            throw std::system_error(error, std::generic_category(), "EE pthread_join");
        m_joinable = false;
    }

private:
    static void *entry(void *opaque) noexcept
    {
        auto *self = static_cast<SwitchGameThread *>(opaque);
        self->m_run();
        return nullptr;
    }

    std::function<void()> m_requestStop;
    std::function<void()> m_run;
    pthread_t m_thread{};
    bool m_joinable = false;
};
