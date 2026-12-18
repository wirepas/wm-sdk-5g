/* Copyright 2026 Wirepas Ltd. All Rights Reserved.
 *
 * See file LICENSE.txt for full license details.
 *
 */

/**
 * \file    provisioning_payload.c
 * \brief   Wire format of the provisioning configuration, shared by the
 *          Remote API 0xC001 handler (provisioning_config.c) and the
 *          dual-MCU CSAP attribute CSAP_ATTR_PROVISIONING_CONFIG (csap.c).
 */

#include "provisioning_payload.h"
#include "crc.h"
#include "util.h"

#include <string.h>

/** UID type for UUID version 4 */
#define PROV_UID_TYPE_UUID_V4 0x01

// Check that the struct member sizes are equal, otherwise the values may not fit when doing a copy.
_Static_assert( (member_size(struct provisioning_config_req, uid) == member_size(provisioning_uid_t, uid)),
                "Struct members \"uid\" must be of equal size");

/**
 * Populate the provisioning settings from a parsed write request payload.
 * The uid length is capped to the size of the settings uid member.
 */
static settings_validation_ret_e populate_provisioning_settings(
    const struct provisioning_config_req *req,
    provisioning_settings_t *settings)
{
    settings_validation_ret_e ret = SETTINGS_OK;

    settings->method = req->method;
    settings->nb_retry = req->retry;
    settings->timeout_s = req->timeout;

    uint8_t length = req->uid_len;

    if (length > sizeof(settings->prov_uid.uid))
    {
        length = sizeof(settings->prov_uid.uid);
        ret = SETTINGS_UID_INVALID_LENGTH;
    }

    settings->prov_uid_len = length;
    memcpy(settings->prov_uid.uid,
           req->uid,
           length);
    memcpy(settings->prov_keys.enc_key,
           req->enc_key,
           sizeof(settings->prov_keys.enc_key));
    memcpy(settings->prov_keys.auth_key,
           req->auth_key,
           sizeof(settings->prov_keys.auth_key));

    return ret;
}

settings_validation_ret_e Provisioning_payload_parse(
    const uint8_t * payload,
    uint8_t payload_len,
    provisioning_settings_t * settings)
{
    const struct provisioning_config_req * req
        = (const struct provisioning_config_req *)payload;

    // The uid length field is part of the fixed size area
    if (payload_len < PROVISIONING_CONFIG_FIXED_SIZE
        || payload_len != PROVISIONING_CONFIG_FIXED_SIZE + req->uid_len)
    {
        // The uid received does not have a length within accepted limits
        return SETTINGS_UID_INVALID_LENGTH;
    }

    settings_validation_ret_e ret = populate_provisioning_settings(req, settings);

    if (ret == SETTINGS_OK)
    {
        ret = validate_settings(settings);
    }

    return ret;
}

void Provisioning_payload_build_resp(
    const provisioning_settings_t * settings,
    struct provisioning_config_resp * resp)
{
    // The checksum covers the encryption key followed by the authentication
    // key, while the settings store them in the opposite order.
    uint8_t keys[PROV_KEY_SIZE_BYTES * 2];
    memcpy(keys, settings->prov_keys.enc_key, PROV_KEY_SIZE_BYTES);
    memcpy(keys + PROV_KEY_SIZE_BYTES,
           settings->prov_keys.auth_key,
           PROV_KEY_SIZE_BYTES);

    resp->method = settings->method;
    resp->retry = settings->nb_retry;
    resp->timeout = settings->timeout_s;
    resp->keys_crc16 = Crc_fromBuffer(keys, sizeof(keys));
    resp->uid_len = settings->prov_uid_len;
    memcpy( &resp->uid,
            &settings->prov_uid.uid,
            settings->prov_uid_len);
}

/**
 * \brief   Constant‑time equality check over a buffer against a single byte.
 * \note    No early exits; single pass; branch‑stable to avoid timing side channels.
 * \param   buf     Pointer to the input buffer.
 * \param   len     Number of bytes to check.
 * \param   target  Byte value to compare every element against.
 * \return  true if every byte in [buf, len] equals \p target; false otherwise.
 */
static bool is_all_equal_byte(const uint8_t *buf, size_t len, uint8_t target)
{
    uint8_t diff_or = 0;

    for (size_t i = 0; i < len; ++i)
    {
        diff_or |= (uint8_t)(buf[i] ^ target);
    }

    return (diff_or == 0);
}


/**
 * \brief   Validate that the extended UID length and content are acceptable.
 * \note    Requirements:
 *          - Length must match extended UID layout: 2 type bytes + 16 + 16 = 34.
 *          - UID types must be UUIDv4 for both authenticator and node.
 * \param   s   Provisioning settings containing the UID and metadata.
 */
static settings_validation_ret_e validate_extended_uid(
    const provisioning_settings_t *s)
{
    const uint8_t expected_len =(uint8_t)
        (2 + // types
         PROV_AUTH_UID_SIZE_BYTES +
         PROV_UUID_SIZE_BYTES); // = 34 bytes

    if (s->prov_uid_len != expected_len)
    {
        return SETTINGS_UID_INVALID_LENGTH;
    }

    // Check UID types.
    if (s->prov_uid.authenticator_uid_type != PROV_UID_TYPE_UUID_V4 ||
        s->prov_uid.node_uid_type != PROV_UID_TYPE_UUID_V4) {
        return SETTINGS_EUID_INVALID_TYPE;
    }

    return SETTINGS_OK;
}

/**
 * \brief   Validate that both provisioning keys (AK and EK) are non‑trivial.
 * \note    Each key is fixed length (PROV_KEY_SIZE_BYTES). Reject keys that are
 *          all 0x00 or all 0xFF.
 * \param   s   Provisioning settings containing the keys.
 */
static settings_validation_ret_e validate_provisioning_keys(
    const provisioning_settings_t *s)
{
    if (is_all_equal_byte(s->prov_keys.auth_key, PROV_KEY_SIZE_BYTES, 0x00) ||
        is_all_equal_byte(s->prov_keys.auth_key, PROV_KEY_SIZE_BYTES, 0xFF) ||
        is_all_equal_byte(s->prov_keys.enc_key, PROV_KEY_SIZE_BYTES, 0x00) ||
        is_all_equal_byte(s->prov_keys.enc_key, PROV_KEY_SIZE_BYTES, 0xFF))
    {
        return SETTINGS_INVALID_KEY;
    }
    else {
        return SETTINGS_OK;
    }
}


/**
 * \brief   Validate a provisioning settings structure.
 * \note    Checks performed:
 *          - Non‑NULL pointer.
 *          - Valid provisioning method (one of provisioning_method_e).
 *          - UID length within [1, PROV_UID_MAX_SIZE_BYTES].
 *          - Extended UID validity when method requires it.
 *          - Non‑zero timeout.
 *          - Provisioning keys validity when method is secured.
 * \param   settings    Pointer to provisioning settings.
 */
settings_validation_ret_e validate_settings(
    const provisioning_settings_t* settings)
{
    if (NULL == settings)
    {
        return SETTINGS_INVALID;
    }

    // Valid provisioning method?
    // Not a switch on the enum: with USE_STACK_PROVISIONING the method enum
    // only lists the extended-UID values and the other cases would not compile.
    if (settings->method != PROV_METHOD_UNSECURED &&
        settings->method != PROV_METHOD_SECURED &&
        settings->method != PROV_METHOD_EXTENDED_UID &&
        settings->method != PROV_METHOD_EXTENDED_UID_KEY_MGMT)
    {
        return SETTINGS_INVALID_METHOD;
    }

    // UID min, max bounds
    if (settings->prov_uid_len == 0 ||
        settings->prov_uid_len > PROV_UID_MAX_SIZE_BYTES)
    {
        return SETTINGS_UID_INVALID_LENGTH;
    }

    // Valid extended UID?
    settings_validation_ret_e v = validate_extended_uid(settings);
    if (PROV_METHOD_IS_EXTENDED_UID(settings->method) &&
        v != SETTINGS_OK) {
        return v;
    }

    // Timeout ok?
    if (settings->timeout_s == 0)
    {
        return SETTINGS_INVALID_TIMEOUT;
    }

    // Valid keys, if needed?
    if (PROV_METHOD_IS_SECURED(settings->method)) {
        v = validate_provisioning_keys(settings);
        if (v != SETTINGS_OK) {
           return v;
        }
    }

    return SETTINGS_OK;
}
