#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ScAutoTestNext {
    char target_nro[64];
    char next_args[128];
    bool finished;
} ScAutoTestNext;

/* Evaluates captured VM/process stdout against required markers for step_id. */
bool sc_autotest_evaluate_output(const char *step_id, int status_code,
                                 const char *stdout_path, char *detail,
                                 size_t detail_capacity);

/* Records result of step_id in autotest-state.json, marks the next pending step
 * as "running" atomically, and fills next->target_nro / next->next_args. */
bool sc_autotest_record_and_advance(const char *runtime_root, const char *step_id,
                                    bool passed, uint64_t elapsed_ms,
                                    const char *detail, const char *stdout_log,
                                    const char *stderr_log, ScAutoTestNext *next);

/* Returns the step ID after "--autotest=" or "--test=" in argv, or NULL. */
const char *sc_autotest_parse_arg(int argc, char **argv, bool *is_autotest);

#ifdef __cplusplus
}
#endif
