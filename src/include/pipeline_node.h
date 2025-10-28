#ifndef PIPELINE_NODE_H
#define PIPELINE_NODE_H

#include <iostream>
#include <chrono>
#include <thread>
#include <atomic>
#include <mutex>

// Alias for time point for cleaner code
using TimePoint = std::chrono::steady_clock::time_point;

class PipelineNode {
protected:
    std::unique_ptr<std::thread> thread_;
    std::atomic<bool> running_{false};
    std::string name_;

    // --- Statistics ---
    std::atomic<long long> processing_count_{0};
    TimePoint start_time_;
    std::mutex stats_mutex_;

    /**
     * @brief The pure virtual function that holds the main logic for each node.
     */
    virtual void process_loop() = 0;

public:
    PipelineNode(const std::string& name) : name_(name) {}
    virtual ~PipelineNode() { stop(); }

    void start() {
        if (!running_) {
            running_ = true;
            start_time_ = std::chrono::steady_clock::now();
            thread_.reset(new std::thread(&PipelineNode::process_loop, this));
            std::cout << name_ << " started (TID: " << thread_->get_id() << ").\n";
        }
    }

    virtual void stop() {
        if (running_) {
            running_ = false;
            if (thread_ && thread_->joinable()) {
                thread_->join();
            }
            std::cout << name_ << " stopped.\n";
        }
    }

    /**
     * @brief Reports the current statistics for the node.
     * @return A pair: (Total Count, Throughput in items/second)
     */
    std::pair<long long, double> get_stats() const {
        long long count = processing_count_.load();
        auto now = std::chrono::steady_clock::now();
        
        // Calculate total elapsed seconds
        std::chrono::duration<double> elapsed = now - start_time_;
        double elapsed_seconds = elapsed.count();
        
        double throughput = (elapsed_seconds > 0) ? (double)count / elapsed_seconds : 0.0;
        
        return {count, throughput};
    }
    
    const std::string& get_name() const { return name_; }
};

#endif // PIPELINE_NODE_H