#ifndef RENDERER_NODE_H
#define RENDERER_NODE_H

#include "video_radar_data.h"
#include "thread_safe_queue.h"
#include "pipeline_node.h"

class RendererNode : public PipelineNode {
private:
    ThreadSafeQueue<VideoRadarData>& input_queue_;
    // ... (GLFW/OpenGL/PBO members would be here) ...

    // Note: This process_loop is typically NOT used for the main thread, 
    // as the render loop is run directly by PipelineManager::render_loop().
    // We leave it empty or use it as a placeholder if T3 was a worker thread.
    void process_loop() override {} 

public:
    // This method contains the core rendering logic needed by PipelineManager::render_loop()
    bool try_render_frame() {
        VideoRadarData current_frame;
        if (!input_queue_.try_pop(current_frame)) {
            return false;
        }

        // Frame skipping logic: always skip stale frames in the queue
        VideoRadarData skipped_frame;
        while (input_queue_.try_pop(skipped_frame)) {
             current_frame = std::move(skipped_frame); 
        }

        // Execute PBO upload and drawing
        // upload_texture_pbo(current_frame); 
        // draw_scene();
        
        processing_count_++; // Increment stat for a successfully rendered frame
        return true;
    }
    
    RendererNode(ThreadSafeQueue<VideoRadarData>& input_q)
        : PipelineNode("OpenGL Renderer (T3)"), input_queue_(input_q) {
        // Since T3 runs on the main thread, the thread_ member is not used.
    }
};

#endif // RENDERER_NODE_H