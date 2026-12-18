/* Copyright 2026 Wirepas Ltd. All Rights Reserved.
 *
 * See file LICENSE.txt for full license details.
 *
 */
#ifndef _PROVISIONING_PAYLOAD_H_
#define _PROVISIONING_PAYLOAD_H_

#include "provisioning.h"
#include <stddef.h>
#include <stdint.h>

/** \brief Validation result codes for provisioning settings */
typedef enum
{
    SETTINGS_OK = 0,
    SETTINGS_INVALID = 1, // catch-all
    SETTINGS_UID_INVALID_LENGTH = 2,
    SETTINGS_EUID_INVALID_TYPE = 3,
    SETTINGS_INVALID_KEY = 4,
    SETTINGS_INVALID_TIMEOUT = 5,
    SETTINGS_INVALID_METHOD = 6,
} settings_validation_ret_e;

/**
 * \brief   Overlay struct for the provisioning configuration write request
 *          payload. The layout is shared by the Remote API 0xC001 attribute
 *          and the dual-MCU CSAP attribute CSAP_ATTR_PROVISIONING_CONFIG.
 */
struct __attribute__((packed)) provisioning_config_req
{
    /** Provisioning method */
    uint8_t  method;
    /** Number of retries of attempting joing beacons scan.*/
    uint8_t  retry;
    /** Timeout */
    uint16_t timeout;
    /** Encryption key for encrypting provisioning data packets with AES128 CTR */
    uint8_t  enc_key[16];
    /** Authentication key for authenticating provisioning data packets with OMAC */
    uint8_t  auth_key[16];
    /** Length of the uid field, valid values 1-79 */
    uint8_t  uid_len;
    /** UID of the node, maximum size 79 bytes */
    uint8_t  uid[79];
};

/** The number of bytes taken by the fields until the uid array. */
#define PROVISIONING_CONFIG_FIXED_SIZE offsetof(struct provisioning_config_req, uid)

/**
 * \brief   Overlay struct for the provisioning configuration read response
 *          payload. Both the Remote API 0xC001 read and the dual-MCU CSAP
 *          read of CSAP_ATTR_PROVISIONING_CONFIG respond with this layout.
 *          The keys are never read back, only their CRC16 checksum.
 */
struct __attribute__((packed)) provisioning_config_resp
{
    /** Provisioning method */
    uint8_t  method;
    /** Number of retries of attempting joing beacons scan.*/
    uint8_t  retry;
    /** Timeout */
    uint16_t timeout;
    /** CRC16 checksum for the encryption and authentication key */
    uint16_t keys_crc16;
    /** Length of the uid field, valid values 1-79 */
    uint8_t  uid_len;
    /** UID of the node, maximum size 79 bytes */
    uint8_t  uid[79];
};

#define PROVISIONING_CONFIG_RESP_FIXED_SIZE offsetof(struct provisioning_config_resp, uid)

/**
 * \brief   Validate a provisioning settings structure.
 * \note    Checks performed:
 *          - Non-NULL pointer.
 *          - Valid provisioning method (one of provisioning_method_e).
 *          - UID length within [1, PROV_UID_MAX_SIZE_BYTES].
 *          - Extended UID validity when method requires it.
 *          - Non-zero timeout.
 *          - Provisioning keys validity when method is secured.
 * \param   settings    Pointer to provisioning settings.
 */
settings_validation_ret_e validate_settings(
    const provisioning_settings_t* settings);

/**
 * \brief   Parse and validate a provisioning configuration payload as
 *          received by the Remote API 0xC001 attribute or the dual-MCU CSAP
 *          attribute CSAP_ATTR_PROVISIONING_CONFIG.
 * \param   payload      Pointer to the received payload.
 * \param   payload_len  Payload length in bytes.
 * \param   settings      Provisioning settings to populate.
 * \return  SETTINGS_OK if the payload is valid and \p settings is populated,
 *          SETTINGS_UID_INVALID_LENGTH if the payload length does not match
 *          the uid length field (or the uid length itself is out of bounds),
 *          otherwise the code returned by validate_settings().
 */
settings_validation_ret_e Provisioning_payload_parse(
    const uint8_t * payload,
    uint8_t payload_len,
    provisioning_settings_t * settings);

/**
 * \brief   Build the provisioning configuration read response from
 *          provisioning settings: method, retries, timeout, CRC16 of the
 *          encryption and authentication keys (keys are never read back),
 *          uid length and uid.
 * \param   settings    Provisioning settings to build the response from.
 * \param   resp        Response to fill in.
 */
void Provisioning_payload_build_resp(
    const provisioning_settings_t * settings,
    struct provisioning_config_resp * resp);

#endif // _PROVISIONING_PAYLOAD_H_
