#include <catch2/catch_test_macros.hpp>

#include <MazeBuilder/async_logger.h>

#include <fmt/format.h>

#if defined(MAZE_BUILDER_WITH_THREADS)
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#endif
#include <string>
#include <vector>

using namespace mazes;

TEST_CASE (
"async_logger delivers queued messages"
,
"[async_logger]"
)
{
#if defined(MAZE_BUILDER_WITH_THREADS)
    std::mutex mtx;
    std::condition_variable cv;
#endif
    std::vector<std::string> received;

    auto &&logger = async_logger::instance();
    logger->set_sink([&](std::string_view msg)
                     {
#if defined(MAZE_BUILDER_WITH_THREADS)
                         std::lock_guard<std::mutex> lock(mtx);
#endif
                         received.emplace_back(msg);
#if defined(MAZE_BUILDER_WITH_THREADS)
                         cv.notify_one();
#endif
                     });

    logger->log(fmt::format("maze {}", 42));

#if defined(MAZE_BUILDER_WITH_THREADS)
    std::unique_lock<std::mutex> lock(mtx);
    const bool ok = cv.wait_for(lock, std::chrono::milliseconds(500), [&]()
                                { return !received.empty(); });

    REQUIRE(ok);
    lock.unlock();
#endif
    logger->flush();
    REQUIRE_FALSE(received.empty());
    REQUIRE(received.front() == "maze 42");

    logger->set_sink(nullptr);
    logger->flush();
}

TEST_CASE("async_logger uses the configured delivery mode", "[async_logger]")
{
    async_logger logger;
    std::vector<std::string> received;
#if defined(MAZE_BUILDER_WITH_THREADS)
    const auto caller = std::this_thread::get_id();
    std::thread::id delivery_thread;
#endif
    logger.set_sink([&](std::string_view message)
    {
#if defined(MAZE_BUILDER_WITH_THREADS)
        delivery_thread = std::this_thread::get_id();
#endif
        received.emplace_back(message);
    });

    logger.log("first");
#if !defined(MAZE_BUILDER_WITH_THREADS)
    REQUIRE(received == std::vector<std::string>{"first"});
#endif
    logger.flush();
    REQUIRE(received == std::vector<std::string>{"first"});
#if defined(MAZE_BUILDER_WITH_THREADS)
    REQUIRE(delivery_thread != caller);
#endif
    logger.stop();
    logger.log("after stop");
    logger.flush();
    REQUIRE(received == std::vector<std::string>{"first"});
}
