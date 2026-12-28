#include <MazeBuilder/async_logger.h>

#include <memory>
#include <string>
#include <utility>

#if defined(MAZE_BUILDER_WITH_THREADS)
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#endif

#include <fmt/format.h>

namespace mazes
{
    namespace
    {
        void default_sink(std::string_view message)
        {
            fmt::println("{}", message);
        }
    }

    class async_logger::impl
    {
    public:
        explicit impl(sink_type sink)
            : msg_sink(std::move(sink))
        {
#if defined(MAZE_BUILDER_WITH_THREADS)
            worker = std::thread(
                [this]()
                {
                    run();
                });
#endif
        }

        ~impl()
        {
            stop();
        }

        void log(std::string message)
        {
#if !defined(MAZE_BUILDER_WITH_THREADS)
            if (stopped)
            {
                return;
            }

            const sink_type sink = msg_sink;
            if (sink)
            {
                sink(message);
            }

#else

            {
                std::lock_guard lock(mutex);

                if (stopped)
                {
                    return;
                }

                queue.push_back(std::move(message));
            }

            condition.notify_one();

#endif
        }

        void flush()
        {
#if defined(MAZE_BUILDER_WITH_THREADS)

            std::unique_lock lock(mutex);

            drained.wait(lock, [this]
            {
                return queue.empty() && active == 0;
            });

#endif
        }

        void stop() noexcept
        {
#if defined(MAZE_BUILDER_WITH_THREADS)
            {
                std::lock_guard lock(mutex);

                if (stopped)
                {
                    return;
                }

                stopped = true;
            }

            if (worker.joinable())
            {
                condition.notify_all();
                worker.join();
            }
#else
            stopped = true;
#endif
        }

        void set_sink(sink_type sink)
        {
#if defined(MAZE_BUILDER_WITH_THREADS)
            std::lock_guard lock(mutex);
#endif
            msg_sink = std::move(sink);
        }

    private:
#if defined(MAZE_BUILDER_WITH_THREADS)
        void run()
        {
            while (true)
            {
                std::string message;
                sink_type sink;

                {
                    std::unique_lock lock(mutex);

                    condition.wait(lock, [this]
                    {
                        return stopped || !queue.empty();
                    });

                    // Finish queued messages before stopping.
                    if (queue.empty())
                    {
                        break;
                    }

                    message = std::move(queue.front());
                    queue.pop_front();

                    ++active;
                    sink = msg_sink;
                }

                try
                {
                    if (sink)
                    {
                        sink(message);
                    }
                }
                catch (...)
                {
                    // Logging must never terminate the application.
                }

                {
                    std::lock_guard lock(mutex);

                    --active;

                    if (queue.empty() && active == 0)
                    {
                        drained.notify_all();
                    }
                }
            }

            {
                std::lock_guard lock(mutex);
                drained.notify_all();
            }
        }

        mutable std::mutex mutex;

        std::condition_variable condition;
        std::condition_variable drained;

        std::deque<std::string> queue;
        std::thread worker;

        std::size_t active{0};
#endif
        sink_type msg_sink;
        bool stopped{false};
    };

    async_logger::async_logger()
        : pimpl_(std::make_unique<impl>(default_sink))
    {
    }

    // Defined here (not defaulted in the header) since impl must be complete for unique_ptr's deleter.
    async_logger::~async_logger() = default;

    void async_logger::log(std::string_view message) const
    {
        pimpl_->log(std::string{message});
    }

    void async_logger::flush() const
    {
        pimpl_->flush();
    }

    void async_logger::stop() const noexcept
    {
        pimpl_->stop();
    }

    void async_logger::set_sink(sink_type sink)
    {
        pimpl_->set_sink(std::move(sink));
    }
} // namespace mazes
