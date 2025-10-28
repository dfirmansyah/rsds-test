#include <iostream>

#include "include/video_radar_data.h"
#include "include/thread_safe_queue.h"
// #include "include/decoder_node.h"
// #include "include/udp_receiver.h"
#include "include/receiver_node.h"
#include "include/spx_decoder_node.h"
#include "include/renderer_node.h"
#include "include/pipeline_manager.h"

// --- V. Main Execution ---

int main()
{
  std::cout << "Starting RSDS Pipeline\n";

  PipelineManager manager;

  try
  {
    manager.start_pipeline();
  }
  catch (const std::exception &e)
  {
    std::cerr << "Pipeline Error: " << e.what() << std::endl;
  }

  manager.stop_pipeline();
  std::cout << "Application finished.\n";

  return 0;
}