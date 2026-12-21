/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod_plugin.h -- Apple-ABI C-COM AudioServerPlugIn host interface.
 * Loads third-party HAL driver bundles from /Library/Audio/Plug-Ins/HAL/.
 */

#ifndef EDEN_COREAUDIOD_PLUGIN_H
#define EDEN_COREAUDIOD_PLUGIN_H

#include "coreaudiod_proto.h"
#include <stdint.h>

#define CA_HAL_PLUGIN_DIR "/Library/Audio/Plug-Ins/HAL"

/* Minimal Apple-ABI C-COM AudioServerPlugInHostInterface */
typedef struct AudioServerPlugInHostInterface {
    int32_t (*PropertiesChanged)(const struct AudioServerPlugInHostInterface *inHost,
                                 uint32_t inObjectID,
                                 uint32_t inNumberAddresses,
                                 const void *inAddresses);
    int32_t (*CopyFromStorage)(const struct AudioServerPlugInHostInterface *inHost,
                               const void *inKey,
                               const void **outData);
    int32_t (*WriteToStorage)(const struct AudioServerPlugInHostInterface *inHost,
                              const void *inKey,
                              const void *inData);
    int32_t (*DeleteFromStorage)(const struct AudioServerPlugInHostInterface *inHost,
                                 const void *inKey);
    int32_t (*RequestDeviceConfigurationChange)(const struct AudioServerPlugInHostInterface *inHost,
                                                uint32_t inDeviceObjectID,
                                                uint64_t inChangeAction,
                                                void *inChangeInfo);
} AudioServerPlugInHostInterface;

typedef const AudioServerPlugInHostInterface *AudioServerPlugInHostRef;

/* Minimal Apple-ABI C-COM AudioServerPlugInDriverInterface */
typedef struct AudioServerPlugInDriverInterface {
    void    *_reserved;
    int32_t (*QueryInterface)(void *inDriver, const uint8_t inUUID[16], void **outInterface);
    uint32_t (*AddRef)(void *inDriver);
    uint32_t (*Release)(void *inDriver);
    int32_t (*Initialize)(void *inDriver, AudioServerPlugInHostRef inHost);
    int32_t (*CreateDevice)(void *inDriver, const void *inDescription,
                            const void *inClientInfo, uint32_t *outDeviceObjectID);
    int32_t (*DestroyDevice)(void *inDriver, uint32_t inDeviceObjectID);
    int32_t (*AddDeviceClient)(void *inDriver, uint32_t inDeviceObjectID, const void *inClientInfo);
    int32_t (*RemoveDeviceClient)(void *inDriver, uint32_t inDeviceObjectID, const void *inClientInfo);
    int32_t (*PerformDeviceConfigurationChange)(void *inDriver, uint32_t inDeviceObjectID,
                                                uint64_t inChangeAction, void *inChangeInfo);
    int32_t (*AbortDeviceConfigurationChange)(void *inDriver, uint32_t inDeviceObjectID,
                                              uint64_t inChangeAction, void *inChangeInfo);
    uint8_t (*HasProperty)(void *inDriver, uint32_t inObjectID, int32_t inClientPID, const void *inAddress);
    int32_t (*IsPropertySettable)(void *inDriver, uint32_t inObjectID, int32_t inClientPID,
                                  const void *inAddress, uint8_t *outIsSettable);
    int32_t (*GetPropertyDataSize)(void *inDriver, uint32_t inObjectID, int32_t inClientPID,
                                   const void *inAddress, uint32_t inQualifierSize,
                                   const void *inQualifierData, uint32_t *outDataSize);
    int32_t (*GetPropertyData)(void *inDriver, uint32_t inObjectID, int32_t inClientPID,
                               const void *inAddress, uint32_t inQualifierSize,
                               const void *inQualifierData, uint32_t inDataSize,
                               uint32_t *outDataSize, void *outData);
    int32_t (*SetPropertyData)(void *inDriver, uint32_t inObjectID, int32_t inClientPID,
                               const void *inAddress, uint32_t inQualifierSize,
                               const void *inQualifierData, uint32_t inDataSize,
                               const void *inData);
    int32_t (*StartIO)(void *inDriver, uint32_t inDeviceObjectID, uint32_t inClientID);
    int32_t (*StopIO)(void *inDriver, uint32_t inDeviceObjectID, uint32_t inClientID);
    int32_t (*GetZeroTimeStamp)(void *inDriver, uint32_t inDeviceObjectID, uint32_t inClientID,
                                double *outSampleTime, uint64_t *outHostTime, uint64_t *outSeed);
    int32_t (*WillDoIOOperation)(void *inDriver, uint32_t inDeviceObjectID, uint32_t inClientID,
                                 uint32_t inOperationID, uint8_t *outWillDo, uint8_t *outWillDoInPlace);
    int32_t (*BeginIOOperation)(void *inDriver, uint32_t inDeviceObjectID, uint32_t inClientID,
                                uint32_t inOperationID, uint32_t inIOBufferFrameSize, const void *inIOCycleInfo);
    int32_t (*DoIOOperation)(void *inDriver, uint32_t inDeviceObjectID, uint32_t inStreamObjectID,
                             uint32_t inClientID, uint32_t inOperationID, uint32_t inIOBufferFrameSize,
                             const void *inIOCycleInfo, void *ioMainBuffer, void *ioSecondaryBuffer);
    int32_t (*EndIOOperation)(void *inDriver, uint32_t inDeviceObjectID, uint32_t inClientID,
                              uint32_t inOperationID, uint32_t inIOBufferFrameSize, const void *inIOCycleInfo);
} AudioServerPlugInDriverInterface;

typedef AudioServerPlugInDriverInterface **AudioServerPlugInDriverRef;

typedef struct {
    void                       *dl_handle;
    AudioServerPlugInDriverRef  driver;
    char                        name[64];
    char                        path[256];
    uint32_t                    device_id;
} ca_loaded_plugin_t;

typedef void (*ca_plugin_notify_fn)(uint32_t object_id, uint32_t selector,
                                    uint32_t scope, uint32_t element);

uint32_t ca_plugin_host_scan(const char *dir_path,
                             ca_loaded_plugin_t *out_plugins,
                             uint32_t max_plugins,
                             ca_plugin_notify_fn notify_cb);

void ca_plugin_host_unload_all(ca_loaded_plugin_t *plugins, uint32_t count);

#endif /* EDEN_COREAUDIOD_PLUGIN_H */
