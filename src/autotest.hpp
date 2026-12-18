#pragma once
#include "metadata.hpp"
#include "switchcraft/autotest.h"
#include <string>
#include <vector>

namespace sc {

struct AutoTestStepDef {
    std::string id;
    std::string target_nro;
    std::string title_zh;
    std::string title_en;
    std::vector<std::string> required_markers;
};

struct AutoTestStepState {
    std::string id;
    std::string target_nro;
    std::string title_zh;
    std::string title_en;
    std::string status = "untested"; // untested|pending|running|pass|fail|crashed|skipped
    std::string detail;
    std::string stdout_log;
    std::string stderr_log;
    uint64_t elapsed_ms = 0;
};

struct AutoTestSuiteState {
    std::string run_id;
    bool active = false;
    unsigned current_index = 0;
    unsigned passed_count = 0;
    unsigned failed_count = 0;
    unsigned crashed_count = 0;
    unsigned pending_count = 0;
    std::vector<AutoTestStepState> steps;
};

const std::vector<AutoTestStepDef> &autotest_catalog();
std::string autotest_state_path(const std::string &runtime_root);

AutoTestSuiteState autotest_load(const std::string &runtime_root);
void autotest_save(const std::string &runtime_root, const AutoTestSuiteState &state);

/* Converts any stale "running" step left by a crash into "crashed" and clears active flag. */
AutoTestSuiteState autotest_reconcile_crashed(const std::string &runtime_root);

/* Resets all steps to pending, marks step 0 "running", and returns the first NRO launch command. */
ScAutoTestNext autotest_start_all(const std::string &runtime_root);

/* Starts a single step without queuing remaining steps; marks that step "running". */
ScAutoTestNext autotest_start_single(const std::string &runtime_root, const std::string &step_id);

/* Resumes the next pending step (or skips any previously crashed step) and marks it "running". */
ScAutoTestNext autotest_resume(const std::string &runtime_root);

/* Clears all previous results back to "untested". */
AutoTestSuiteState autotest_reset(const std::string &runtime_root);

} // namespace sc
