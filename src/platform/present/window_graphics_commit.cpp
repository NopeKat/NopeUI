#include "window_graphics.h"

namespace nopeui {

// The commit thread, its queue and the throttle that paces it.

// CommitThreadMain
void WindowGraphics::CommitThreadMain() noexcept {
        const HRESULT com_result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        for (;;) {
            std::unique_lock<std::mutex> lock(commit_mutex_);
            commit_cv_.wait(lock, [this] {
                return !commit_running_ || !commit_queue_.empty();
            });
            if (!commit_running_) {
                break;
            }

            const auto job = commit_queue_.front();
            commit_queue_.pop_front();
            commit_in_flight_ = job.surface_index;
            lock.unlock();

            const auto commit_start = std::chrono::steady_clock::now();
            HRESULT result = E_FAIL;
            if (visual_ != nullptr && surfaces_[job.surface_index].surface != nullptr) {
                result = visual_->SetContent(surfaces_[job.surface_index].surface.Get());
                if (SUCCEEDED(result)) {
                    result = dcomp_device_->Commit();
                }
            }
            const auto commit_end = std::chrono::steady_clock::now();

            FrameLatency latency;
            latency.sequence = job.sequence;
            latency.queue_ms = std::chrono::duration<double, std::milli>(
                commit_start - job.submit_time).count();
            latency.commit_ms = std::chrono::duration<double, std::milli>(
                commit_end - commit_start).count();
            latency.present_ms = MillisecondsToNextVblank(job.submit_qpc);

            lock.lock();
            last_latency_ = latency;
            last_commit_ms_ = latency.commit_ms;
            surface_busy_[job.surface_index] = false;
            commit_in_flight_ = -1;
            if (SUCCEEDED(result)) {
                commit_count_.fetch_add(1, std::memory_order_relaxed);
                ++queue_stats_.completed;
            }
            commit_cv_.notify_all();
        }
        if (com_result == S_OK || com_result == S_FALSE) {
            CoUninitialize();
        }
}

// SetCommitThrottle
void WindowGraphics::SetCommitThrottle(bool enabled) noexcept {
        throttle_commits_ = enabled;
        if (!enabled) {
            Present();
        }
}

// UpdateCommitInterval
void WindowGraphics::UpdateCommitInterval() noexcept {
        commit_interval_ms_ = QueryRefreshIntervalMilliseconds(hwnd_);
}

// SetAsyncCommit
void WindowGraphics::SetAsyncCommit(bool enabled) noexcept {
        if (enabled == async_commit_) {
            return;
        }
        if (enabled && flip_model_) {
            return;
        }

        if (enabled) {
            async_commit_ = true;
            const int content_width = PixelWidth();
            const int content_height = PixelHeight();
            auto resized = Resize(content_width, content_height, true);
            if (!resized.ok() || surface_count_ < async_surface_count_) {
                async_commit_ = false;
                draw_index_ = 0;
                return;
            }
            if (!commit_thread_.joinable()) {
                commit_thread_ = std::thread([this] { CommitThreadMain(); });
            }
            draw_index_ = 1;
            full_redraw_required_ = true;
            return;
        }

        WaitForAllCommits();
        async_commit_ = false;
        draw_index_ = 0;
        const int content_width = PixelWidth();
        const int content_height = PixelHeight();
        Resize(content_width, content_height, true);
        full_redraw_required_ = true;
}

// WaitForSurface
void WindowGraphics::WaitForSurface(int index) noexcept {
        std::unique_lock<std::mutex> lock(commit_mutex_);
        if (!surface_busy_[index]) {
            return;
        }

        const auto wait_start = std::chrono::steady_clock::now();
        commit_cv_.wait(lock, [this, index] {
            return !surface_busy_[index];
        });
        ++queue_stats_.waits;
        queue_stats_.total_wait_ms += std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - wait_start).count();
}

// WaitForAllCommits
void WindowGraphics::WaitForAllCommits() noexcept {
        std::unique_lock<std::mutex> lock(commit_mutex_);
        commit_cv_.wait(lock, [this] {
            for (int index = 0; index < kMaxAsyncSurfaces; ++index) {
                if (surface_busy_[index]) {
                    return false;
                }
            }
            return commit_in_flight_ < 0;
        });
}

// DropQueuedCommits
void WindowGraphics::DropQueuedCommits() noexcept {
        std::unique_lock<std::mutex> lock(commit_mutex_);
        while (!commit_queue_.empty()) {
            const auto job = commit_queue_.front();
            commit_queue_.pop_front();
            surface_busy_[job.surface_index] = false;
            ++queue_stats_.dropped;
        }
        commit_cv_.notify_all();
}

// QueueCommit
void WindowGraphics::QueueCommit(         int index,         std::uint64_t sequence,         std::chrono::steady_clock::time_point submit_time,         LONGLONG submit_qpc) noexcept {
        std::lock_guard<std::mutex> lock(commit_mutex_);
        if (commit_queue_.size() >= kMaxQueuedCommits) {
            const auto dropped = commit_queue_.front();
            commit_queue_.pop_front();
            surface_busy_[dropped.surface_index] = false;
            ++queue_stats_.dropped;
        }
        surface_busy_[index] = true;
        commit_queue_.push_back(CommitJob{index, sequence, submit_time, submit_qpc});
        queue_stats_.submitted++;
        queue_stats_.max_depth = std::max(
            queue_stats_.max_depth,
            static_cast<std::uint32_t>(commit_queue_.size()));
        commit_cv_.notify_one();
}

// StopCommitThread
void WindowGraphics::StopCommitThread() noexcept {
        if (!commit_thread_.joinable()) {
            return;
        }

        {
            std::lock_guard<std::mutex> lock(commit_mutex_);
            commit_running_ = false;
        }
        commit_cv_.notify_all();
        commit_thread_.join();
}

// CommitDue
bool WindowGraphics::CommitDue() const noexcept {
        if (!throttle_commits_) {
            return true;
        }
        if (last_commit_time_ == std::chrono::steady_clock::time_point{}) {
            return true;
        }
        const auto interval =
            std::chrono::duration<double, std::milli>(commit_interval_ms_ * 0.95);
        return std::chrono::steady_clock::now() - last_commit_time_ >= interval;
}

// ScheduleCommit
void WindowGraphics::ScheduleCommit() noexcept {
        if (commit_timer_active_ || hwnd_ == nullptr) {
            return;
        }
        const UINT interval = static_cast<UINT>(std::ceil(commit_interval_ms_));
        commit_timer_active_ =
            SetTimer(hwnd_, kCommitTimerId, interval, nullptr) != 0;
}

// CancelCommitTimer
void WindowGraphics::CancelCommitTimer() noexcept {
        if (commit_timer_active_ && hwnd_ != nullptr) {
            KillTimer(hwnd_, kCommitTimerId);
        }
        commit_timer_active_ = false;
}

}  // namespace nopeui
