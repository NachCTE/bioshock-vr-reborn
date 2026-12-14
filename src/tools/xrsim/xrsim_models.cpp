// xrsim_models.cpp - XR_EXT_render_model and XR_EXT_interaction_render_model, so controller models can be checked without
// a headset. BVR_XRSIM_CONTROLLER_MODEL names the .glb file both hands get, at the grip pose. Without it the extensions
// are not offered. No node is animatable.
#include "xrsim_internal.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace xrsim {

namespace {

const char* model_path() {
    static char path[MAX_PATH] = "";
    GetEnvironmentVariableA("BVR_XRSIM_CONTROLLER_MODEL", path, sizeof(path));
    return path;
}

bool read_model(std::vector<uint8_t>& out) {
    FILE* f = nullptr;
    if (fopen_s(&f, model_path(), "rb") != 0 || !f) return false;
    uint8_t buffer[65536];
    for (size_t n; (n = fread(buffer, 1, sizeof(buffer), f)) > 0;) out.insert(out.end(), buffer, buffer + n);
    fclose(f);
    return !out.empty();
}

// Ids and handles are the hand plus one.
int model_hand(XrRenderModelEXT h) { return h == static_cast<XrRenderModelEXT>(1) ? 0 : h == static_cast<XrRenderModelEXT>(2) ? 1 : -1; }

} // namespace

bool models_offered() { return model_path()[0] != '\0'; }

XRAPI_ATTR XrResult XRAPI_CALL xrsim_EnumerateInteractionRenderModelIds(XrSession, const XrInteractionRenderModelIdsEnumerateInfoEXT*,
                                                                        uint32_t capacity, uint32_t* count,
                                                                        XrRenderModelIdEXT* ids) {
    if (!count) return XR_ERROR_VALIDATION_FAILURE;
    *count = 2;
    if (capacity == 0) return XR_SUCCESS;
    if (capacity < 2 || !ids) return XR_ERROR_SIZE_INSUFFICIENT;
    ids[0] = 1;
    ids[1] = 2;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_CreateRenderModel(XrSession, const XrRenderModelCreateInfoEXT* info, XrRenderModelEXT* out) {
    if (!info || !out) return XR_ERROR_VALIDATION_FAILURE;
    if (info->renderModelId != 1 && info->renderModelId != 2) return XR_ERROR_RENDER_MODEL_ID_INVALID_EXT;
    *out = static_cast<XrRenderModelEXT>(info->renderModelId);
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_DestroyRenderModel(XrRenderModelEXT m) {
    return model_hand(m) < 0 ? XR_ERROR_HANDLE_INVALID : XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_GetRenderModelProperties(XrRenderModelEXT m, const XrRenderModelPropertiesGetInfoEXT*,
                                                              XrRenderModelPropertiesEXT* out) {
    if (model_hand(m) < 0) return XR_ERROR_HANDLE_INVALID;
    if (!out) return XR_ERROR_VALIDATION_FAILURE;
    memset(&out->cacheId, 0x5A, sizeof(out->cacheId)); // one file for both hands
    out->animatableNodeCount = 0;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_CreateRenderModelSpace(XrSession, const XrRenderModelSpaceCreateInfoEXT* info, XrSpace* out) {
    if (!info || !out) return XR_ERROR_VALIDATION_FAILURE;
    const int hand = model_hand(info->renderModel);
    return hand < 0 ? XR_ERROR_HANDLE_INVALID : create_grip_space(hand, out);
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_CreateRenderModelAsset(XrSession, const XrRenderModelAssetCreateInfoEXT* info,
                                                            XrRenderModelAssetEXT* out) {
    if (!info || !out) return XR_ERROR_VALIDATION_FAILURE;
    *out = static_cast<XrRenderModelAssetEXT>(1);
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_DestroyRenderModelAsset(XrRenderModelAssetEXT) { return XR_SUCCESS; }
XRAPI_ATTR XrResult XRAPI_CALL xrsim_GetRenderModelAssetData(XrRenderModelAssetEXT, const XrRenderModelAssetDataGetInfoEXT*,
                                                             XrRenderModelAssetDataEXT* out) {
    if (!out) return XR_ERROR_VALIDATION_FAILURE;
    std::vector<uint8_t> file;
    if (!read_model(file)) {
        XRSIM_LOG("xrsim: controller model '%s' cannot be read", model_path());
        return XR_ERROR_RUNTIME_FAILURE;
    }
    out->bufferCountOutput = static_cast<uint32_t>(file.size());
    if (out->bufferCapacityInput == 0) return XR_SUCCESS;
    if (out->bufferCapacityInput < file.size() || !out->buffer) return XR_ERROR_SIZE_INSUFFICIENT;
    memcpy(out->buffer, file.data(), file.size());
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_GetRenderModelAssetProperties(XrRenderModelAssetEXT, const XrRenderModelAssetPropertiesGetInfoEXT*,
                                                                   XrRenderModelAssetPropertiesEXT* out) {
    return out && out->nodePropertyCount == 0 ? XR_SUCCESS : XR_ERROR_VALIDATION_FAILURE;
}
XRAPI_ATTR XrResult XRAPI_CALL xrsim_GetRenderModelState(XrRenderModelEXT m, const XrRenderModelStateGetInfoEXT*,
                                                         XrRenderModelStateEXT* out) {
    if (model_hand(m) < 0) return XR_ERROR_HANDLE_INVALID;
    return out && out->nodeStateCount == 0 ? XR_SUCCESS : XR_ERROR_VALIDATION_FAILURE;
}

PFN_xrVoidFunction model_proc(const char* name) {
    static const struct {
        const char* name;
        PFN_xrVoidFunction fn;
    } kProcs[] = {
#define P(n) {"xr" #n "EXT", reinterpret_cast<PFN_xrVoidFunction>(xrsim_##n)}
        P(EnumerateInteractionRenderModelIds), P(CreateRenderModel), P(DestroyRenderModel), P(GetRenderModelProperties),
        P(CreateRenderModelSpace), P(CreateRenderModelAsset), P(DestroyRenderModelAsset), P(GetRenderModelAssetData),
        P(GetRenderModelAssetProperties), P(GetRenderModelState),
#undef P
    };
    for (const auto& p : kProcs)
        if (strcmp(name, p.name) == 0) return p.fn;
    return nullptr;
}

} // namespace xrsim
