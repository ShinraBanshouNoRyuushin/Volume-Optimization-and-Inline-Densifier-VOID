#pragma once

#include "void_config.hpp"
#include "void_exclusions.hpp"
#include "void_utils.hpp"
#include "void_version.hpp"
#include "void_privilege.hpp"
#include "void_wof.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace void_app {

struct ScannedFile {
    std::wstring path;
    uint64_t     logical_size       = 0;
    uint64_t     on_disk_size       = 0;
    DWORD        file_attributes    = 0;
    bool         already_compressed = false;
};

struct CandidateFile {
    std::wstring path;
    uint64_t     logical_size  = 0;
    uint64_t     on_disk_before = 0;
    uint64_t     est_after     = 0;
};

struct EngineProgress {
    std::wstring phase; // L"enumerate", L"phase1", L"phase2"
    uint64_t     done                = 0;
    uint64_t     total               = 0;
    uint64_t     total_logical_bytes = 0;
    uint64_t     total_on_disk_bytes = 0;
    uint64_t     estimated_savings   = 0;
    uint64_t     candidates_found    = 0;
    int64_t      actual_saved        = 0;
    double       elapsed_sec         = 0.0;
    double       eta_sec             = 0.0;
    double       throughput_bps      = 0.0;
    uint64_t     files_compressed    = 0;
    uint64_t     files_skipped       = 0;
    uint64_t     files_failed        = 0;
};

struct EngineSummary {
    bool          stopped             = false;
    bool          failed              = false;
    OperationMode mode                = OperationMode::Compress;
    uint64_t      files_found         = 0;
    uint64_t      candidates_total    = 0;
    uint64_t      files_done          = 0;
    uint64_t      files_succeeded     = 0;
    uint64_t      files_skipped       = 0;
    uint64_t      files_failed        = 0;
    uint64_t      total_logical_bytes = 0;
    uint64_t      total_on_disk_before = 0;
    uint64_t      total_on_disk_after  = 0;
    uint64_t      potential_savings   = 0;
    int64_t       actual_saved        = 0;
    double        elapsed_sec         = 0.0;
    double        throughput_bps      = 0.0;
};

struct EngineCallbacks {
    std::function<void(LogLevel, const std::wstring&)> on_log;
    std::function<void(const EngineProgress&)>         on_progress;
    std::function<void(const EngineSummary&)>          on_finished;
};

class VoidEngine {
public:
    VoidEngine() = default;
    ~VoidEngine() {
        request_stop();
        join();
    }

    VoidEngine(const VoidEngine&)            = delete;
    VoidEngine& operator=(const VoidEngine&) = delete;

    bool start(const VoidSettings& settings, EngineCallbacks callbacks) {
        if (running_.exchange(true)) return false;
        stop_flag_.store(false);
        paused_.store(false);
        settings_  = settings;
        callbacks_ = std::move(callbacks);
        worker_    = std::thread([this]() { run_pipeline(); });
        return true;
    }

    void pause() {
        paused_.store(true);
    }

    void resume() {
        {
            std::lock_guard<std::mutex> lk(pause_mtx_);
            paused_.store(false);
        }
        pause_cv_.notify_all();
    }

    void request_stop() {
        stop_flag_.store(true);
        resume();
    }

    void join() {
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    [[nodiscard]] bool is_running() const noexcept { return running_.load(); }
    [[nodiscard]] bool is_paused()  const noexcept { return paused_.load(); }

private:
    void wait_if_paused() {
        if (!paused_.load()) return;
        std::unique_lock<std::mutex> lk(pause_mtx_);
        pause_cv_.wait(lk, [this]() { return !paused_.load() || stop_flag_.load(); });
    }

    void emit_log(LogLevel lvl, const std::wstring& msg) {
        if (static_cast<uint32_t>(lvl) > static_cast<uint32_t>(settings_.log_level)) return;
        if (callbacks_.on_log) callbacks_.on_log(lvl, msg);
    }

    void emit_progress(const EngineProgress& p, bool force = false) {
        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lk(emit_mtx_);
            if (!force && (now - last_emit_) < std::chrono::milliseconds(75)) {
                return;
            }
            last_emit_ = now;
        }
        if (callbacks_.on_progress) callbacks_.on_progress(p);
    }

    void run_pipeline() {
        const auto t_start = std::chrono::steady_clock::now();
        EngineSummary sum{};
        sum.mode = settings_.operation_mode;

        try {
            const std::wstring mode_str =
                settings_.operation_mode == OperationMode::Compress   ? L"COMPRESS" :
                settings_.operation_mode == OperationMode::Decompress ? L"DECOMPRESS" :
                                                                        L"ANALYZE";
            emit_log(LogLevel::Info,
                     std::format(L"Starting VOID [{}] on {} (engine: {}, algorithm: {})...",
                                 mode_str, settings_.target_path,
                                 settings_.engine_backend == EngineBackend::DirectWof ? L"Direct WOF API" : L"compact.exe",
                                 algorithm_name(settings_.algorithm)));

            // Phase 1a: Parallel FindFirstFileExW Enumeration
            std::vector<ScannedFile> files = phase1a_enumerate();
            sum.files_found = files.size();
            for (const auto& f : files) {
                sum.total_logical_bytes  += f.logical_size;
                sum.total_on_disk_before += f.on_disk_size;
            }

            if (stop_flag_.load()) {
                sum.stopped = true;
                finish(sum, t_start);
                return;
            }
            if (files.empty()) {
                emit_log(LogLevel::Warn, L"No files found after applying exclusions.");
                sum.total_on_disk_after = sum.total_on_disk_before;
                finish(sum, t_start);
                return;
            }

            // Phase 1b: Bounded Parallel Estimation / Candidate Selection
            uint64_t potential_savings = 0;
            std::vector<CandidateFile> candidates =
                phase1b_estimate(files, sum.total_logical_bytes, sum.total_on_disk_before, potential_savings);
            sum.candidates_total  = candidates.size();
            sum.potential_savings = potential_savings;

            if (stop_flag_.load()) {
                sum.stopped = true;
                sum.total_on_disk_after = sum.total_on_disk_before;
                finish(sum, t_start);
                return;
            }

            emit_log(LogLevel::Info,
                     std::format(L"Scan complete: {} candidate(s) of {} files | Logical: {} | On-Disk: {} | Est. savings: {}",
                                 format_count(candidates.size()), format_count(files.size()),
                                 format_bytes(sum.total_logical_bytes),
                                 format_bytes(sum.total_on_disk_before),
                                 format_bytes(potential_savings)));

            if (settings_.operation_mode == OperationMode::Analyze || candidates.empty()) {
                if (settings_.operation_mode == OperationMode::Analyze) {
                    emit_log(LogLevel::Info, L"Analyze-Only mode complete (no files modified).");
                } else {
                    emit_log(LogLevel::Warn, L"No eligible candidate files under current settings.");
                }
                sum.total_on_disk_after = sum.total_on_disk_before;
                finish(sum, t_start);
                return;
            }

            // Phase 2: Bounded Parallel WOF Compression or Decompression
            phase2_execute(candidates, sum);
            finish(sum, t_start);
        } catch (const std::exception& ex) {
            emit_log(LogLevel::Error, L"Unhandled engine error: " + utf8_to_wide(ex.what()));
            sum.failed  = true;
            sum.stopped = true;
            finish(sum, t_start);
        }
    }

    void finish(EngineSummary& sum, std::chrono::steady_clock::time_point t_start) {
        sum.elapsed_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t_start).count();
        if (sum.elapsed_sec > 0.001) {
            sum.throughput_bps = static_cast<double>(sum.total_logical_bytes) / sum.elapsed_sec;
        }
        running_.store(false);
        if (callbacks_.on_finished) callbacks_.on_finished(sum);
    }

    std::vector<ScannedFile> phase1a_enumerate() {
        const auto t0 = std::chrono::steady_clock::now();
        const CompiledExclusions rules =
            CompiledExclusions::compile(settings_.exclude_paths, settings_.exclude_keywords);

        std::error_code ec;
        std::wstring root = std::filesystem::absolute(std::filesystem::path(settings_.target_path), ec).wstring();
        std::replace(root.begin(), root.end(), L'/', L'\\');
        while (root.size() > 3 && root.back() == L'\\') root.pop_back();

        std::deque<std::wstring> dir_queue;
        dir_queue.push_back(root);
        std::mutex              q_mtx;
        std::condition_variable q_cv;
        std::atomic<size_t>     active_workers{0};

        std::vector<ScannedFile> results;
        std::mutex               res_mtx;
        std::atomic<uint64_t>    total_logical{0};
        std::atomic<uint64_t>    total_disk{0};
        std::atomic<uint64_t>    skipped_dirs{0};

        const uint32_t n_threads = std::clamp(settings_.disk_io_threads.value_or(16), 1U, 64U);

        auto worker_fn = [&]() {
            ScopedThreadPrivilege priv_guard(PrivilegeManager::instance().duplicate_worker_token());
            for (;;) {
                wait_if_paused();
                if (stop_flag_.load()) return;

                std::wstring dir;
                {
                    std::unique_lock<std::mutex> lk(q_mtx);
                    q_cv.wait(lk, [&]() {
                        return !dir_queue.empty() || active_workers.load() == 0 || stop_flag_.load();
                    });
                    if (stop_flag_.load() || (dir_queue.empty() && active_workers.load() == 0)) {
                        return;
                    }
                    dir = std::move(dir_queue.front());
                    dir_queue.pop_front();
                    active_workers.fetch_add(1);
                }

                std::wstring pattern = to_long_path(dir);
                if (!pattern.empty() && pattern.back() != L'\\') pattern += L'\\';
                pattern += L'*';

                WIN32_FIND_DATAW fd{};
                HANDLE hFind = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd,
                                                FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
                if (hFind == INVALID_HANDLE_VALUE) {
                    skipped_dirs.fetch_add(1);
                } else {
                    std::vector<std::wstring> subdirs;
                    std::vector<ScannedFile>  local_files;
                    do {
                        if (stop_flag_.load()) break;
                        const std::wstring_view name(fd.cFileName);
                        if (name == L"." || name == L"..") continue;

                        const bool is_reparse = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
                        const bool is_dir     = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

                        std::wstring full_path = dir;
                        if (!full_path.empty() && full_path.back() != L'\\') full_path += L'\\';
                        full_path += name;

                        const std::wstring norm_low = to_lower_str(full_path);
                        const std::wstring name_low = to_lower_str(name);

                        if (is_dir) {
                            if (is_reparse) continue; // Never follow junctions/symlinks
                            if (rules.is_excluded(norm_low, name_low)) {
                                emit_log(LogLevel::Trace, L"exclude dir: " + full_path);
                                continue;
                            }
                            subdirs.push_back(std::move(full_path));
                        } else {
                            if (rules.is_excluded(norm_low, name_low)) {
                                emit_log(LogLevel::Trace, L"exclude file: " + full_path);
                                continue;
                            }
                            const uint64_t lsz = (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) |
                                                 static_cast<uint64_t>(fd.nFileSizeLow);
                            // Fix #1: Real on-disk size via GetCompressedFileSizeW
                            const uint64_t dsz = get_on_disk_size(full_path, lsz);
                            ScannedFile sf{};
                            sf.path            = std::move(full_path);
                            sf.logical_size    = lsz;
                            sf.on_disk_size    = dsz;
                            sf.file_attributes = fd.dwFileAttributes;
                            total_logical.fetch_add(lsz);
                            total_disk.fetch_add(dsz);
                            local_files.push_back(std::move(sf));
                        }
                    } while (FindNextFileW(hFind, &fd));
                    FindClose(hFind);

                    if (!subdirs.empty()) {
                        std::lock_guard<std::mutex> lk(q_mtx);
                        for (auto& sd : subdirs) dir_queue.push_back(std::move(sd));
                        q_cv.notify_all();
                    }
                    if (!local_files.empty()) {
                        size_t cur_count = 0;
                        {
                            std::lock_guard<std::mutex> lk(res_mtx);
                            results.insert(results.end(),
                                           std::make_move_iterator(local_files.begin()),
                                           std::make_move_iterator(local_files.end()));
                            cur_count = results.size();
                        }
                        EngineProgress p{};
                        p.phase               = L"enumerate";
                        p.done                = cur_count;
                        p.total_logical_bytes = total_logical.load();
                        p.total_on_disk_bytes = total_disk.load();
                        p.elapsed_sec         = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                        emit_progress(p);
                    }
                }

                if (active_workers.fetch_sub(1) == 1) {
                    std::lock_guard<std::mutex> lk(q_mtx);
                    if (dir_queue.empty()) q_cv.notify_all();
                }
            }
        };

        std::vector<std::thread> pool;
        pool.reserve(n_threads);
        for (uint32_t i = 0; i < n_threads; ++i) pool.emplace_back(worker_fn);
        for (auto& t : pool) t.join();

        EngineProgress p{};
        p.phase               = L"enumerate";
        p.done                = results.size();
        p.total_logical_bytes = total_logical.load();
        p.total_on_disk_bytes = total_disk.load();
        p.elapsed_sec         = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        emit_progress(p, true);

        if (skipped_dirs.load() > 0) {
            emit_log(LogLevel::Warn,
                     std::format(L"Skipped {} inaccessible/protected director(ies).", format_count(skipped_dirs.load())));
        }
        return results;
    }

    std::vector<CandidateFile> phase1b_estimate(std::vector<ScannedFile>& files,
                                                uint64_t total_logical,
                                                uint64_t total_disk,
                                                uint64_t& out_potential_savings) {
        const auto     t0       = std::chrono::steady_clock::now();
        const uint64_t total    = files.size();
        const uint64_t min_bytes = static_cast<uint64_t>(settings_.min_size_kb) * 1024ULL;
        const uint32_t n_threads = std::clamp(settings_.disk_io_threads.value_or(16), 1U, 64U);

        std::atomic<size_t>   next_idx{0};
        std::atomic<uint64_t> completed{0};
        std::atomic<uint64_t> est_savings{0};
        std::atomic<uint64_t> cand_count{0};
        std::vector<CandidateFile> candidates;
        std::mutex                 cand_mtx;

        auto worker_fn = [&]() {
            ScopedThreadPrivilege priv_guard(PrivilegeManager::instance().duplicate_worker_token());
            const auto& incomp = incompressible_extensions();
            for (;;) {
                wait_if_paused();
                if (stop_flag_.load()) return;

                const size_t idx = next_idx.fetch_add(1);
                if (idx >= files.size()) return;
                const auto& f = files[idx];

                bool     select    = false;
                uint64_t est_after = f.on_disk_size;

                if (settings_.operation_mode == OperationMode::Decompress) {
                    // Fix #2: Accurate WOF + legacy LZNT1 detection for Decompress mode
                    const auto st = query_compression_state(f.path, f.file_attributes, f.logical_size);
                    if (st.is_compressed) {
                        select    = true;
                        est_after = f.logical_size;
                    }
                } else {
                    if (f.logical_size >= min_bytes) {
                        const std::wstring ext = extract_ext_lower(f.path);
                        if (!incomp.contains(ext)) {
                            bool already = false;
                            if (settings_.skip_compressed && !settings_.dry_run) {
                                // Fix #2: True WOF reparse + legacy LZNT1 check
                                const auto st = query_compression_state(f.path, f.file_attributes, f.logical_size);
                                already = st.is_compressed;
                            }
                            if (!already) {
                                if (settings_.estimate_mode == EstimateMode::Fast) {
                                    est_after = static_cast<uint64_t>(
                                        static_cast<double>(f.logical_size) * fast_estimate_ratio(ext));
                                } else {
                                    est_after = estimate_compressed_size(f.path, f.logical_size);
                                }
                                if (est_after < static_cast<uint64_t>(static_cast<double>(f.logical_size) * 0.97)) {
                                    select = true;
                                }
                            }
                        }
                    }
                }

                if (select) {
                    const uint64_t gain = (f.on_disk_size > est_after) ? (f.on_disk_size - est_after) : 0;
                    est_savings.fetch_add(gain);
                    cand_count.fetch_add(1);
                    CandidateFile cf{};
                    cf.path           = f.path;
                    cf.logical_size   = f.logical_size;
                    cf.on_disk_before = f.on_disk_size;
                    cf.est_after      = est_after;
                    std::lock_guard<std::mutex> lk(cand_mtx);
                    candidates.push_back(std::move(cf));
                }

                const uint64_t done = completed.fetch_add(1) + 1;
                const double   el   = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                EngineProgress p{};
                p.phase               = L"phase1";
                p.done                = done;
                p.total               = total;
                p.total_logical_bytes = total_logical;
                p.total_on_disk_bytes = total_disk;
                p.estimated_savings   = est_savings.load();
                p.candidates_found    = cand_count.load();
                p.elapsed_sec         = el;
                p.eta_sec             = (done > 0) ? (el / static_cast<double>(done)) * static_cast<double>(total - done) : 0.0;
                emit_progress(p, done == total);
            }
        };

        std::vector<std::thread> pool;
        pool.reserve(n_threads);
        for (uint32_t i = 0; i < n_threads; ++i) pool.emplace_back(worker_fn);
        for (auto& t : pool) t.join();

        out_potential_savings = est_savings.load();
        return candidates;
    }

    void phase2_execute(const std::vector<CandidateFile>& candidates, EngineSummary& sum) {
        const auto     t0        = std::chrono::steady_clock::now();
        const uint64_t total     = candidates.size();
        const uint32_t n_threads = std::clamp(settings_.compression_threads.value_or(8), 1U, 64U);
        const uint32_t ram_cap   = settings_.ram_limit_mb.value_or(0);
        const bool     decomp    = (settings_.operation_mode == OperationMode::Decompress);

        std::atomic<size_t>   next_idx{0};
        std::atomic<uint64_t> done_cnt{0};
        std::atomic<uint64_t> ok_cnt{0};
        std::atomic<uint64_t> skip_cnt{0};
        std::atomic<uint64_t> fail_cnt{0};
        std::atomic<uint64_t> processed_logical{0};
        std::atomic<int64_t>  actual_saved{0};

        auto worker_fn = [&]() {
            ScopedThreadPrivilege priv_guard(PrivilegeManager::instance().duplicate_worker_token());
            for (;;) {
                wait_if_paused();
                if (stop_flag_.load()) return;

                const size_t idx = next_idx.fetch_add(1);
                if (idx >= candidates.size()) return;
                const auto& c = candidates[idx];

                WofOpResult res{};
                if (settings_.dry_run) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(4));
                    res.ok           = true;
                    res.logical_size = c.logical_size;
                    res.size_before  = c.on_disk_before;
                    res.size_after   = decomp ? c.logical_size : c.est_after;
                } else if (settings_.engine_backend == EngineBackend::DirectWof) {
                    res = decomp ? decompress_file_direct_wof(c.path)
                                 : compress_file_direct_wof(c.path, settings_.algorithm);
                } else {
                    res = compress_file_compact_exe(c.path, settings_.algorithm, ram_cap, decomp);
                }

                if (res.ok) {
                    if (res.not_beneficial || res.skipped) {
                        skip_cnt.fetch_add(1);
                        emit_log(LogLevel::Trace, L"[SKIP] " + c.path);
                    } else {
                        ok_cnt.fetch_add(1);
                        const int64_t delta = static_cast<int64_t>(res.size_before) - static_cast<int64_t>(res.size_after);
                        actual_saved.fetch_add(delta);
                        emit_log(LogLevel::Trace,
                                 std::format(L"[OK] {} ({} -> {})",
                                             c.path, format_bytes(res.size_before), format_bytes(res.size_after)));
                    }
                } else {
                    fail_cnt.fetch_add(1);
                    emit_log(LogLevel::Warn,
                             std::format(L"[FAIL err={}] {}", res.win32_error, c.path));
                }

                processed_logical.fetch_add(c.logical_size);
                const uint64_t done  = done_cnt.fetch_add(1) + 1;
                const double   el    = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                const int64_t  saved = actual_saved.load();
                const uint64_t cur_disk = (saved >= 0 && sum.total_on_disk_before > static_cast<uint64_t>(saved))
                                              ? (sum.total_on_disk_before - static_cast<uint64_t>(saved))
                                              : (sum.total_on_disk_before + static_cast<uint64_t>(-saved));

                EngineProgress p{};
                p.phase               = L"phase2";
                p.done                = done;
                p.total               = total;
                p.total_logical_bytes = sum.total_logical_bytes;
                p.total_on_disk_bytes = cur_disk;
                p.estimated_savings   = sum.potential_savings;
                p.actual_saved        = saved;
                p.elapsed_sec         = el;
                p.eta_sec             = (done > 0) ? (el / static_cast<double>(done)) * static_cast<double>(total - done) : 0.0;
                p.throughput_bps      = (el > 0.001) ? static_cast<double>(processed_logical.load()) / el : 0.0;
                p.files_compressed    = ok_cnt.load();
                p.files_skipped       = skip_cnt.load();
                p.files_failed        = fail_cnt.load();
                emit_progress(p, done == total);
            }
        };

        std::vector<std::thread> pool;
        pool.reserve(n_threads);
        for (uint32_t i = 0; i < n_threads; ++i) pool.emplace_back(worker_fn);
        for (auto& t : pool) t.join();

        sum.files_done      = done_cnt.load();
        sum.files_succeeded = ok_cnt.load();
        sum.files_skipped   = skip_cnt.load();
        sum.files_failed    = fail_cnt.load();
        sum.actual_saved    = actual_saved.load();
        sum.total_on_disk_after =
            (sum.actual_saved >= 0 && sum.total_on_disk_before > static_cast<uint64_t>(sum.actual_saved))
                ? (sum.total_on_disk_before - static_cast<uint64_t>(sum.actual_saved))
                : (sum.total_on_disk_before + static_cast<uint64_t>(-sum.actual_saved));
        sum.stopped = stop_flag_.load() && sum.files_done < total;

        emit_log(LogLevel::Info,
                 std::format(L"{} complete: {}/{} files ({} ok, {} skipped, {} failed) | On-disk delta: {}",
                             decomp ? L"Decompression" : L"Compression",
                             format_count(sum.files_done), format_count(total),
                             format_count(sum.files_succeeded), format_count(sum.files_skipped),
                             format_count(sum.files_failed), format_bytes_signed(sum.actual_saved)));
    }

    VoidSettings            settings_{};
    EngineCallbacks         callbacks_{};
    std::thread             worker_{};
    std::atomic<bool>       running_{false};
    std::atomic<bool>       stop_flag_{false};
    std::atomic<bool>       paused_{false};
    std::mutex              pause_mtx_{};
    std::condition_variable pause_cv_{};
    std::mutex              emit_mtx_{};
    std::chrono::steady_clock::time_point last_emit_{};
};

} // namespace void_app
