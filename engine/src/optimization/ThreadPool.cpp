#include "optimization/ThreadPool.hpp"

#include <algorithm>

namespace orbit
{
    // --------------------------------
    // 1. 기본 Worker 개수
    // --------------------------------

    std::size_t ThreadPool::defaultWorkerCount() noexcept
    {
        const auto hint =
            std::thread::hardware_concurrency();

        return std::clamp<std::size_t>(
            hint,
            1,
            MaxWorkers
        );
    }

    // --------------------------------
    // 2. ThreadPool 생성자
    // --------------------------------

    ThreadPool::ThreadPool(std::size_t workerCount)
    {
        if (workerCount == 0 ||
            workerCount > MaxWorkers)
        {
            throw std::invalid_argument(
                "Invalid worker count"
            );
        }

        stats_.workerCount = workerCount;

        workers_.reserve(workerCount);

        try
        {
            for (std::size_t i = 0;
                 i < workerCount;
                 ++i)
            {
                workers_.emplace_back(
                    [this]
                    {
                        workerLoop();
                    }
                );
            }
        }
        catch (...)
        {
            // 일부 Worker만 생성된 상태에서
            // 생성 실패가 발생한 경우 정리
            stopAccepting();

            joinWorkers();

            throw;
        }
    }

    // --------------------------------
    // 3. 소멸자
    // --------------------------------

    ThreadPool::~ThreadPool()
    {
        shutdown();
    }

    // --------------------------------
    // 4. Worker 실행 루프
    // --------------------------------

    void ThreadPool::workerLoop()
    {
        currentPool_ = this;

        for (;;)
        {
            std::function<void()> task;

            // --------------------------------
            // Critical Section
            // --------------------------------

            {
                std::unique_lock lock(mutex_);

                // 작업이 들어오거나 종료 요청이
                // 발생할 때까지 대기
                workAvailable_.wait(
                    lock,
                    [this]
                    {
                        return
                            !tasks_.empty() ||
                            !stats_.accepting;
                    }
                );

                // 종료 요청이 들어왔고
                // 남은 작업이 없는 경우 종료
                if (tasks_.empty() &&
                    !stats_.accepting)
                {
                    break;
                }

                // 작업 큐의 맨 앞 작업 가져오기
                task = std::move(tasks_.front());

                tasks_.pop();

                stats_.queued = tasks_.size();

                ++stats_.active;

                stats_.peakActive =
                    std::max(
                        stats_.peakActive,
                        stats_.active
                    );
            }

            // --------------------------------
            // Parallel Execution
            // --------------------------------

            // Mutex를 해제한 상태에서 작업 실행
            task();

            // 작업이 보유한 자원도
            // Mutex 밖에서 해제
            task = {};

            // --------------------------------
            // 작업 완료 통계 갱신
            // --------------------------------

            {
                std::lock_guard lock(mutex_);

                --stats_.active;

                ++stats_.completed;

                // 모든 작업이 완료되면
                // waitIdle() 호출자에게 알림
                if (tasks_.empty() &&
                    stats_.active == 0)
                {
                    idle_.notify_all();
                }
            }
        }

        currentPool_ = nullptr;
    }

    // --------------------------------
    // 5. 자기 자신에 대한 대기 방지
    // --------------------------------

    void ThreadPool::rejectWorkerWait() const
    {
        if (currentPool_ == this)
        {
            throw std::logic_error(
                "Worker cannot wait for its own pool"
            );
        }
    }

    // --------------------------------
    // 6. 모든 작업 완료 대기
    // --------------------------------

    void ThreadPool::waitIdle()
    {
        rejectWorkerWait();

        std::unique_lock lock(mutex_);

        idle_.wait(
            lock,
            [this]
            {
                return
                    tasks_.empty() &&
                    stats_.active == 0;
            }
        );
    }

    // --------------------------------
    // 7. 신규 작업 등록 중단
    // --------------------------------

    void ThreadPool::stopAccepting()
    {
        {
            std::lock_guard lock(mutex_);

            stats_.accepting = false;
        }

        // 대기 중인 모든 Worker를 깨움
        workAvailable_.notify_all();
    }

    // --------------------------------
    // 8. Worker 종료 대기
    // --------------------------------

    void ThreadPool::joinWorkers()
    {
        for (auto& worker : workers_)
        {
            if (worker.joinable())
            {
                worker.join();
            }
        }
    }

    // --------------------------------
    // 9. ThreadPool 종료
    // --------------------------------

    void ThreadPool::shutdown()
    {
        rejectWorkerWait();

        // 여러 호출자가 동시에 shutdown()을
        // 실행하는 것을 방지
        std::lock_guard shutdownLock(
            shutdownMutex_
        );

        stopAccepting();

        // 남아 있는 작업까지 처리한 후 종료
        joinWorkers();
    }

    // --------------------------------
    // 10. 통계 조회
    // --------------------------------

    ThreadPoolStatistics
    ThreadPool::getStatistics() const
    {
        std::lock_guard lock(mutex_);

        return stats_;
    }
}