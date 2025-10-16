#include "include/packet_processor.h"
#include <iostream>
#include <chrono>

// Define the constructor
AbstractPacketProcessor::AbstractPacketProcessor() : running_(false) {}

void AbstractPacketProcessor::start() {
    if (running_) return;
    running_ = true;
    // Launch the private method on a new thread
    processor_thread_ = std::thread(&AbstractPacketProcessor::processLoop, this);
    std::cout << "AbstractPacketProcessor thread started.\n";
}

void AbstractPacketProcessor::stop() {
    if (!running_) return;
    running_ = false;
    // Wake up the waiting thread
    queue_cv_.notify_one(); 
    
    if (processor_thread_.joinable()) {
        processor_thread_.join();
    }
    std::cout << "AbstractPacketProcessor thread stopped.\n";
}

void AbstractPacketProcessor::enqueuePacket(Packet&& p) {
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        packet_queue_.push(std::move(p));
    }
    queue_cv_.notify_one();
}

void AbstractPacketProcessor::processLoop() {
    long long processed_count = 0;
    auto start_time = std::chrono::steady_clock::now();
    const int BATCH_SIZE = 50; 

    while (running_) {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        
        // Wait for data or stop signal
        queue_cv_.wait(lock, [this]{ return !packet_queue_.empty() || !running_; });

        if (!running_ && packet_queue_.empty()) {
            break; 
        }
        
        int processed_in_batch = 0;
        while (!packet_queue_.empty() && processed_in_batch < BATCH_SIZE) {
            Packet p = std::move(packet_queue_.front());
            packet_queue_.pop();
            lock.unlock(); // Release lock while processing

            // Call the derived class's implementation
            processPacket(std::move(p)); 
            
            processed_count++;
            processed_in_batch++;
            
            lock.lock(); // Re-acquire lock
        }

        lock.unlock(); 
        
        // Performance Monitoring
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - start_time).count();
        if (elapsed >= 1) { 
            double pps = (double)processed_count / elapsed;
            std::cout << "Processor Stats: Total=" << processed_count << ", PPS=" << (long long)pps << "\n";
        }
    }
}