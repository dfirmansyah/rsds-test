#ifndef SPX_DECODER_NODE_H
#define SPX_DECODER_NODE_H

#include "video_radar_data.h"
#include "thread_safe_queue.h"
#include "byte_decoder.h"
#include "pipeline_node.h"

class SpxDecoderNode : public PipelineNode
{
private:
  ThreadSafeQueue<RawPacket> &input_queue_;
  ThreadSafeQueue<VideoRadarData> &output_queue_;
  ByteDecoder byte_decoder_;

  void process_loop() override
  {
    RawPacket packet;
    while (running_)
    {
      // Blocking wait
      if (!input_queue_.wait_and_pop(packet))
      {
        break; // Shutdown
      }

      VideoRadarData *vdr = byte_decoder_.processPacket(packet);
      if (vdr != NULL)
      {
        // output_queue_.push(std::move(image_data));
        output_queue_.push(*vdr);
        processing_count_++; // Increment stat after successful process
      }
    }
  }

public:
  SpxDecoderNode(ThreadSafeQueue<RawPacket>& input_q, ThreadSafeQueue<VideoRadarData>& output_q)
      : PipelineNode("Data Decoder (T2)"), byte_decoder_(), input_queue_(input_q), output_queue_(output_q) {}

  // Override stop to signal the input queue to unblock the thread
  void stop() override
  {
    if (running_)
    {
      input_queue_.stop();
      PipelineNode::stop();
    }
  }
};

#endif // SPX_DECODER_NODE_H