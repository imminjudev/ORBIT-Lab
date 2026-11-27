#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace orbit
{
    struct ThreadPoolStatistics
    {
        std::size_t workerCount{0};
        std::size_t submitted{0};
        std::size_t completed{0};
        std::size_t active{0};
        std::size_t queued{0};

        std::size_t peakActive{0};
        std::size_t peakQueued{0};

        bool accepting{true};
    };

    class ThreadPool
    {
    private:
        // Worker Thread 목록
        std::vector<std::thread> workers_;

        // 공통 작업 큐
        std::queue<std::function<void()>> tasks_;

        // 작업 큐 및 통계 보호
        mutable std::mutex mutex_;

        // 동시에 여러 종료 요청이 들어오는 경우 보호
        std::mutex shutdownMutex_;

        // 작업 도착 및 전체 작업 완료 알림
        std::condition_variable workAvailable_;
        std::condition_variable idle_;

        ThreadPoolStatistics stats_;

        // 현재 스레드가 어느 ThreadPool에
        // 소속되어 있는지 식별
        inline static thread_local
            const ThreadPool* currentPool_ = nullptr;

        void workerLoop();

        void stopAccepting();

        void joinWorkers();

        void rejectWorkerWait() const;

    public:
        static constexpr std::size_t MaxWorkers = 256;

        static std::size_t defaultWorkerCount() noexcept;

        explicit ThreadPool(
            std::size_t workerCount = defaultWorkerCount()
        );

        ~ThreadPool();

        // ThreadPool 복사 및 이동 금지
        ThreadPool(const ThreadPool&) = delete;

        ThreadPool& operator=(const ThreadPool&) = delete;

        ThreadPool(ThreadPool&&) = delete;

        ThreadPool& operator=(ThreadPool&&) = delete;

        // --------------------------------
        // 작업 등록 및 Future 반환
        // --------------------------------

        template<class F, class... Args>
        auto submit(F&& function, Args&&... args)
            -> std::future<
                std::invoke_result_t<
                    std::decay_t<F>,
                    std::decay_t<Args>...
                >
            >
        {
            using Result = std::invoke_result_t<
                std::decay_t<F>,
                std::decay_t<Args>...
            >;

            // 함수와 인자를 작업 내부에 보관
            auto callable = [
                fn = std::forward<F>(function),
                values = std::tuple<std::decay_t<Args>...>(
                    std::forward<Args>(args)...
                )
            ]() mutable -> Result
            {
                return std::apply(
                    [&fn](auto&&... items) -> Result
                    {
                        return std::invoke(
                            std::move(fn),
                            std::forward<
                                decltype(items)
                            >(items)...
                        );
                    },
                    std::move(values)
                );
            };

            // 반환값과 예외를 관리하는 비동기 작업
            auto task =
                std::make_shared<
                    std::packaged_task<Result()>
                >(
                    std::move(callable)
                );

            auto future = task->get_future();

            {
                std::lock_guard lock(mutex_);

                // 종료 요청 이후 새로운 작업 등록 금지
                if (!stats_.accepting)
                {
                    throw std::runtime_error(
                        "ThreadPool is closed"
                    );
                }

                tasks_.emplace(
                    [task]
                    {
                        (*task)();
                    }
                );

                ++stats_.submitted;

                stats_.queued = tasks_.size();

                if (stats_.queued > stats_.peakQueued)
                {
                    stats_.peakQueued = stats_.queued;
                }
            }

            // 대기 중인 Worker 하나를 깨움
            workAvailable_.notify_one();

            return future;
        }

        // 등록된 작업이 모두 완료될 때까지 대기
        void waitIdle();

        // 남은 작업을 처리한 후 Worker 종료
        void shutdown();

        // 현재 통계의 스냅샷 반환
        ThreadPoolStatistics getStatistics() const;
    };
}