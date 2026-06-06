#include "debug.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execinfo.h>
#include <vector>

void captured_line(const std::vector<void *> &backtrace_frame_list) {
  if (backtrace_frame_list.empty()) {
    fprintf(stderr, "        <no backtrace>\n");
    return;
  }
  char **resolved_symbols =
      backtrace_symbols(backtrace_frame_list.data(),
                        static_cast<int>(backtrace_frame_list.size()));
  if (resolved_symbols == nullptr) {
    return;
  }
  const char *raw_symbol_line = resolved_symbols[0];
  const char *bracket_start = std::strchr(raw_symbol_line, '[');
  if (bracket_start != nullptr) {
    int line_length = static_cast<int>(bracket_start - raw_symbol_line);
    if (line_length > 0 && raw_symbol_line[line_length - 1] == ' ')
      line_length--;
    fprintf(stderr, "        #0 %.*s\n", line_length, raw_symbol_line);
  } else {
    fprintf(stderr, "        #0 %s\n", raw_symbol_line);
  }
  free(resolved_symbols);
}
