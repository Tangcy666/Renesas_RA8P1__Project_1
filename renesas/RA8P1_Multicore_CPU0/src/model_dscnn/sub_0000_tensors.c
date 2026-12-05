#include "sub_0000_tensors.h"

const TensorInfo sub_0000_tensors_dscnn[] = {
  { "_split_1_command_stream", 1, 4392, "COMMAND_STREAM", 0xffffffff },
  { "_split_1_flash", 2, 77312, "MODEL", 0xffffffff },
  { "_split_1_scratch", 3, 48704, "ARENA", 0x0 },
  { "_split_1_scratch_fast", 4, 48704, "FAST_SCRATCH", 0x0 },
  { "serving_default_keras_tensor_0", 5, 3920, "INPUT_TENSOR", 0x0 },
  { "StatefulPartitionedCall_1_0_70044", 0, 7, "OUTPUT_TENSOR", 0x0 },
};

const size_t sub_0000_tensors_count_dscnn = sizeof(sub_0000_tensors_dscnn) / sizeof(sub_0000_tensors_dscnn[0]);

// Addresses for each input and output buffer inside of the arena
const uint32_t sub_0000_address_serving_default_keras_tensor_0_dscnn = 0x0;
const uint32_t sub_0000_address_StatefulPartitionedCall_1_0_70044_dscnn = 0x0;
