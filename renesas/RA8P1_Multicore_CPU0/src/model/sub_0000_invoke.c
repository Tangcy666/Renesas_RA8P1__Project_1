#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "common_data.h"

#include "sub_0000_tensors.h"
#include "sub_0000_command_stream.h"
#include "sub_0000_model_data.h"

#include "sub_0000_invoke.h"

// Include Ethos-U driver headers (Assumed to be available)
#include "ethosu_driver.h"

// Define arenas with allocation and 16-byte alignment
__attribute__((aligned(16))) uint8_t sub_0000_arena[398560];
// Fast scratch arena not used for Ethos-U55
//  We will not create it for now and reuse the address of the other arena
// __attribute__((aligned(16))) static uint8_t sub_0000_fast_scratch[398560];
uint8_t* sub_0000_fast_scratch = sub_0000_arena;

int sub_0000_invoke(bool clean_outputs) {
  // Initialize base addresses and sizes
  uint64_t base_addrs[8] = {0};
  size_t base_addrs_size[8] = {0};
  int num_base_addrs = 8;

  // Variables for command stream
  uint8_t* cms_data = NULL;
  int cms_size = 0;

  // Prepare base_addrs and base_addrs_size arrays
  // Buffer sub_0000_model with size 2923200 and address: 4294967295
  base_addrs[0] = (uint64_t)(uintptr_t)sub_0000_model_data;
  base_addrs_size[0] = sub_0000_model_data_size;
  // Buffer sub_0000_arena with size 398560 and address: 0
  base_addrs[1] = (uint64_t)(uintptr_t) (sub_0000_arena+0);
  base_addrs_size[1] = 398560;

  // Buffer sub_0000_fast_scratch with size 398560 and address: 0
  base_addrs[2] = (uint64_t)(uintptr_t) (sub_0000_arena+0);
  base_addrs_size[2] = 398560;

  // Buffer input_tensor_0 with size 147456 and address: 196608
  base_addrs[3] = (uint64_t)(uintptr_t) (sub_0000_arena+196608);
  base_addrs_size[3] = 147456;

  // Buffer output_tensor_0 with size 64512 and address: 86016
  if (clean_outputs) {
    memset(sub_0000_arena + 86016, 0, 64512);
  }
  base_addrs[4] = (uint64_t)(uintptr_t) (sub_0000_arena+86016);
  base_addrs_size[4] = 64512;

  // Buffer output_tensor_1 with size 17136 and address: 201936
  if (clean_outputs) {
    memset(sub_0000_arena + 201936, 0, 17136);
  }
  base_addrs[5] = (uint64_t)(uintptr_t) (sub_0000_arena+201936);
  base_addrs_size[5] = 17136;

  // Buffer output_tensor_2 with size 34272 and address: 150528
  if (clean_outputs) {
    memset(sub_0000_arena + 150528, 0, 34272);
  }
  base_addrs[6] = (uint64_t)(uintptr_t) (sub_0000_arena+150528);
  base_addrs_size[6] = 34272;

  // Buffer output_tensor_3 with size 1008 and address: 0
  if (clean_outputs) {
    memset(sub_0000_arena + 0, 0, 1008);
  }
  base_addrs[7] = (uint64_t)(uintptr_t) (sub_0000_arena+0);
  base_addrs_size[7] = 1008;

  // Command stream data
  cms_data = (uint8_t*)sub_0000_command_stream;
  cms_size = (int) sub_0000_command_stream_size;

  // Invoke the Ethos-U driver
  if (num_base_addrs > 8) {
    num_base_addrs = 8;
  }
  int result = ethosu_invoke_v3(&g_ethosu0, cms_data, cms_size, base_addrs, base_addrs_size, num_base_addrs, NULL);

  if (result == -1) {
    // Ethos-U invocation failed
    return -1;
  }

  return 0;
}

/* 异步版本: 使用 ethosu_invoke_async, 立即返回, NPU 在后台运行
 * 调用者需随后调用 ethosu_wait() 回收结果 */
int sub_0000_invoke_async(bool clean_outputs) {
  uint64_t base_addrs[8] = {0};
  size_t base_addrs_size[8] = {0};
  int num_base_addrs = 8;
  uint8_t* cms_data = NULL;
  int cms_size = 0;

  base_addrs[0] = (uint64_t)(uintptr_t)sub_0000_model_data;
  base_addrs_size[0] = sub_0000_model_data_size;
  base_addrs[1] = (uint64_t)(uintptr_t)(sub_0000_arena + 0);
  base_addrs_size[1] = 398560;
  base_addrs[2] = (uint64_t)(uintptr_t)(sub_0000_arena + 0);
  base_addrs_size[2] = 398560;
  base_addrs[3] = (uint64_t)(uintptr_t)(sub_0000_arena + 196608);
  base_addrs_size[3] = 147456;
  if (clean_outputs) {
    memset(sub_0000_arena + 86016, 0, 64512);
  }
  base_addrs[4] = (uint64_t)(uintptr_t)(sub_0000_arena + 86016);
  base_addrs_size[4] = 64512;
  if (clean_outputs) {
    memset(sub_0000_arena + 201936, 0, 17136);
  }
  base_addrs[5] = (uint64_t)(uintptr_t)(sub_0000_arena + 201936);
  base_addrs_size[5] = 17136;
  if (clean_outputs) {
    memset(sub_0000_arena + 150528, 0, 34272);
  }
  base_addrs[6] = (uint64_t)(uintptr_t)(sub_0000_arena + 150528);
  base_addrs_size[6] = 34272;
  if (clean_outputs) {
    memset(sub_0000_arena + 0, 0, 1008);
  }
  base_addrs[7] = (uint64_t)(uintptr_t)(sub_0000_arena + 0);
  base_addrs_size[7] = 1008;

  cms_data = (uint8_t*)sub_0000_command_stream;
  cms_size = (int)sub_0000_command_stream_size;

  if (num_base_addrs > 8) {
    num_base_addrs = 8;
  }
  int result = ethosu_invoke_async(&g_ethosu0, cms_data, cms_size, base_addrs, base_addrs_size, num_base_addrs, NULL);

  if (result == -1) {
    return -1;
  }

  return 0;
}
