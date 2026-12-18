
#include "provisioning_config.h"
#include "provisioning_payload.h"
#include "provisioning.h"

#define DEBUG_LOG_MODULE_NAME "PROV CFG"
#define DEBUG_LOG_MAX_LEVEL LVL_WARNING
#include "debug_log.h"

#include <string.h>
#include <stddef.h>

enum attr_id
{
    ATTR_ID_PROVISIONING_CONFIG = 0xC001,
};

/** Internal status bits. Bits are set and cleared on
 * calls of the write callback. Bits are cleared on
 * update and cancel callbacks.
 * Bit 0: Set when ATTR_ID_PROVISIONING_CONFIG write request is
 *        received and write is successful, cleared when cancel
 *        or update is called.
 *
 * Bits 1-31: reserved for future extensions
 *
 */
static uint16_t m_status;

/** Provision config write received bit, see \ref m_status for more info */
#define STATUS_PROVISIONING_CONFIG_WRITE 0x1

/** Temporary storage for the provisioning config data between the write and update calls */
static struct provisioning_config_req m_provisioning_config;

/** Helper function for writing the provisioning config and building the response. */
static uint8_t write_provisioning_config(app_lib_settings_remote_api_csap_data_t * data);

/** Helper function for reading the provisioning config and building the response. */
static uint8_t read_provisioning_config(app_lib_settings_remote_api_csap_data_t * data);

uint8_t remote_api_csap_write( uint16_t attr_id, uint32_t flags, app_lib_settings_remote_api_csap_data_t * data)
{
    uint8_t res;
    switch (attr_id)
    {
        case ATTR_ID_PROVISIONING_CONFIG:
            // PROVISIONING_CONFIG must be sent in an unicast data packet, otherwise many nodes in a
            // network end up having the same Node UID and Provisioning key pair
            if (!(flags & REMOTE_API_CSAP_WRITE_UNICAST))
            {
                res = REMOTE_API_CSAP_RESPONSE_INVALID_BROADCAST_REQUEST;
                break;
            }

            res = write_provisioning_config(data);
            if (res == REMOTE_API_CSAP_RESPONSE_NONE)
            {
                m_status |= STATUS_PROVISIONING_CONFIG_WRITE;
            }
            break;
        default:
            res = REMOTE_API_CSAP_RESPONSE_UNKNOWN_REQUEST;
            break;
    }

    return res;
}

static uint8_t write_provisioning_config(app_lib_settings_remote_api_csap_data_t * data)
{
    // Check the data length in the request buffer
    if (data->request_buffer_len < PROVISIONING_CONFIG_FIXED_SIZE)
    {
        // Return an error if minimum data amount is not received
        return REMOTE_API_CSAP_RESPONSE_INVALID_LENGTH;
    }

    struct provisioning_config_req * temp_config
        = (struct provisioning_config_req *)data->request_buffer;
    uint8_t uid_len = temp_config->uid_len;
    if (data->request_buffer_len != PROVISIONING_CONFIG_FIXED_SIZE + uid_len)
    {
        // Return an error if the uid received does not have a length within accepted limits
        return REMOTE_API_CSAP_RESPONSE_INVALID_LENGTH;
    }

    // Check that the response buffer has enough space to write the response
    if (data->response_buffer_len < offsetof(struct provisioning_config_resp, uid) + uid_len)
    {
        return REMOTE_API_CSAP_RESPONSE_NO_SPACE_FOR_RESPONSE;
    }

    // Parse and validate the request contents
    provisioning_settings_t settings;
    settings_validation_ret_e validation_result =
        Provisioning_payload_parse(data->request_buffer,
                                   data->request_buffer_len,
                                   &settings);

    switch (validation_result)
    {
        case SETTINGS_OK:
            break;
        case SETTINGS_UID_INVALID_LENGTH:
            return REMOTE_API_CSAP_RESPONSE_INVALID_LENGTH;
        default:
            return REMOTE_API_CSAP_RESPONSE_INVALID_VALUE;
    }

    // Copy request contents to a temporary location
    memcpy(&m_provisioning_config, temp_config,
        PROVISIONING_CONFIG_FIXED_SIZE + uid_len);

    // Write the response
    struct provisioning_config_resp * resp
        = (struct provisioning_config_resp *)data->response_buffer;
    Provisioning_payload_build_resp(&settings, resp);
    data->response_buffer_len = PROVISIONING_CONFIG_RESP_FIXED_SIZE + resp->uid_len;

    return REMOTE_API_CSAP_RESPONSE_NONE;
}

uint8_t remote_api_csap_read( uint16_t attr_id, app_lib_settings_remote_api_csap_data_t * data)
{
    uint8_t res;
    switch (attr_id)
    {
        case ATTR_ID_PROVISIONING_CONFIG:
            res = read_provisioning_config(data);
            break;
        default:
            res = REMOTE_API_CSAP_RESPONSE_UNKNOWN_REQUEST;
            break;
    }

    return res;
}

static uint8_t read_provisioning_config(app_lib_settings_remote_api_csap_data_t * data)
{
    // Check the data length in the request buffer
    if (data->request_buffer_len != 0)
    {
        // Return an error if the request has any data
        return REMOTE_API_CSAP_RESPONSE_INVALID_LENGTH;
    }

    // Write the response
    provisioning_settings_t prov_settings;
    provisioning_ret_e ret = Provisioning_settings_read(&prov_settings);

    if (ret != PROV_RET_OK)
    {
        return REMOTE_API_CSAP_RESPONSE_INVALID_VALUE;
    }

    uint8_t uid_len = prov_settings.prov_uid_len;

    // Check that the uid length and the response buffer are sane for writing
    if (uid_len > PROV_UID_MAX_SIZE_BYTES
        || data->response_buffer_len < offsetof(struct provisioning_config_resp, uid) + uid_len)
    {
        return REMOTE_API_CSAP_RESPONSE_NO_SPACE_FOR_RESPONSE;
    }

    struct provisioning_config_resp * resp
        = (struct provisioning_config_resp *)data->response_buffer;
    Provisioning_payload_build_resp(&prov_settings, resp);

    data->response_buffer_len = PROVISIONING_CONFIG_RESP_FIXED_SIZE + resp->uid_len;

    return REMOTE_API_CSAP_RESPONSE_NONE;
}

app_lib_settings_remote_api_res_e remote_api_csap_update(void)
{

    app_lib_settings_remote_api_res_e result = APP_LIB_SETTINGS_REMOTE_API_RES_NONE;

    bool reset_needed = false;

    if (m_status & STATUS_PROVISIONING_CONFIG_WRITE)
    {
        provisioning_settings_t settings;
        settings_validation_ret_e validation_result =
        Provisioning_payload_parse((const uint8_t *)&m_provisioning_config,
                                   PROVISIONING_CONFIG_FIXED_SIZE +
                                       m_provisioning_config.uid_len,
                                   &settings);

        if (validation_result != SETTINGS_OK)
        {
            // no can do
            return result;
        }

        provisioning_ret_e res = Provisioning_settings_write(&settings);

        if(res != PROV_RET_OK)
        {
            LOG(LVL_ERROR, "Provisioning settings write failed: %d", res);
        }
        reset_needed = true;
        // clear m_provisioning_config
        memset(&m_provisioning_config, 0, sizeof(m_provisioning_config));
    }


    // reset status bits
    m_status = 0;

    if (reset_needed)
    {
        result = APP_LIB_SETTINGS_REMOTE_API_RES_OK_RESET;
    }

    return result;
}

void remote_api_csap_cancel(void)
{
    // Clear the temporary variable m_provisioning_config and status bits

    memset(&m_provisioning_config,0,sizeof(m_provisioning_config));
    m_status = 0;
}
