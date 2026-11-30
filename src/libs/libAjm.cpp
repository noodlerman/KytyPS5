#include "libs/libs.h"
#include "libs/errno.h"
#include "loader/symbolDatabase.h"
#include "common/logging/log.h"

namespace Libs {

LIB_NAME("Ajm", "libSceAjm");

namespace Ajm {

static uint64_t g_next_instance = 0x100;

static int KYTY_SYSV_ABI AjmInitialize(uint64_t reserved, uint64_t* context) {
    PRINT_NAME();
    if (context) *context = 1;
    return OK;
}

static int KYTY_SYSV_ABI AjmFinalize(uint64_t context) {
    PRINT_NAME();
    return OK;
}

static int KYTY_SYSV_ABI AjmModuleRegister(uint64_t context, uint32_t codec_id, int64_t memory_budget) {
    PRINT_NAME();
    return OK;
}

static int KYTY_SYSV_ABI AjmModuleUnregister(uint64_t context, uint32_t codec_id) {
    PRINT_NAME();
    return OK;
}

static int KYTY_SYSV_ABI AjmInstanceCreate(uint64_t context, uint32_t codec_id, uint64_t flags, uint64_t* instance) {
    PRINT_NAME();
    if (instance) *instance = g_next_instance++;
    return OK;
}

static int KYTY_SYSV_ABI AjmInstanceDestroy(uint64_t context, uint64_t instance) {
    PRINT_NAME();
    return OK;
}

static int KYTY_SYSV_ABI AjmBatchStartBuffer(uint64_t context, uint8_t* batch, uint32_t batch_size,
                                               uint32_t priority, void* job_flag, uint64_t* batch_id) {
    PRINT_NAME();
    if (batch_id) *batch_id = 1;
    return OK;
}

static int KYTY_SYSV_ABI AjmBatchWait(uint64_t context, uint64_t batch_id, uint32_t timeout, void* batch_error) {
    PRINT_NAME();
    return OK;
}

static int KYTY_SYSV_ABI AjmBatchCancel(uint64_t context, uint64_t batch_id) {
    PRINT_NAME();
    return OK;
}

static int KYTY_SYSV_ABI AjmDecAt9ParseConfigData(const uint8_t* config, uint32_t config_size, void* out) {
    PRINT_NAME();
    return OK;
}

} // namespace Ajm

LIB_DEFINE(InitAjm_1) {
    LIB_FUNC("7FMiiaB-J1g", Ajm::AjmInstanceCreate);
    LIB_FUNC("wbempVqUFHw", Ajm::AjmInstanceDestroy);
    LIB_FUNC("x3iHoIgTXMg", Ajm::AjmModuleRegister);
    LIB_FUNC("O71XVKG69bk", Ajm::AjmModuleUnregister);
    LIB_FUNC("S4nwrF8FQSA", Ajm::AjmBatchWait);
    LIB_FUNC("C5EkdNJdZkk", Ajm::AjmBatchStartBuffer);
    LIB_FUNC("4XJKJ8MXJZA", Ajm::AjmBatchCancel);
    LIB_FUNC("BMtLHOqfCFE", Ajm::AjmDecAt9ParseConfigData);
    LIB_FUNC("IJseparately", Ajm::AjmInitialize);
    LIB_FUNC("QvNDPzgMcVU", Ajm::AjmFinalize);
}

} // namespace Libs