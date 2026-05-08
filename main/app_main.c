/* Get Start Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include "freertos/FreeRTOS.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "nvs.h"

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(4, 4, 0)
#include "esp_mac.h"
#endif

#include "espnow.h"
#include "espnow_storage.h"
#include "espnow_utils.h"

static const char *TAG = "app_main";
static const char *ALIAS_NAMESPACE = "aliases";
static const char *MYNAME_NAMESPACE = "myname";
static const char *MYNAME_KEY = "name";
static uint32_t s_send_count;
static espnow_addr_t s_last_peer_mac = {0};

static bool app_is_mac_address(const char *str)
{
    espnow_addr_t addr = {0};

    return espnow_mac_str2hex(str, addr) != NULL;
}

static esp_err_t app_alias_get(const char *name, char *mac_str, size_t mac_str_size)
{
    nvs_handle_t handle = 0;
    esp_err_t ret = nvs_open(ALIAS_NAMESPACE, NVS_READONLY, &handle);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = nvs_get_str(handle, name, mac_str, &mac_str_size);
    nvs_close(handle);

    return ret;
}

static bool app_alias_find_by_mac(const uint8_t *mac, char *name, size_t name_size)
{
    char target_mac_str[18] = {0};
    snprintf(target_mac_str, sizeof(target_mac_str), MACSTR, MAC2STR(mac));

    nvs_handle_t handle = 0;
    esp_err_t ret = nvs_open(ALIAS_NAMESPACE, NVS_READONLY, &handle);
    if (ret != ESP_OK) {
        return false;
    }

    nvs_iterator_t it = NULL;
    ret = nvs_entry_find_in_handle(handle, NVS_TYPE_STR, &it);
    while (ret == ESP_OK) {
        nvs_entry_info_t info = {0};
        nvs_entry_info(it, &info);

        char mac_str[18] = {0};
        size_t mac_str_size = sizeof(mac_str);
        if (nvs_get_str(handle, info.key, mac_str, &mac_str_size) == ESP_OK
                && strcmp(mac_str, target_mac_str) == 0) {
            strlcpy(name, info.key, name_size);
            nvs_release_iterator(it);
            nvs_close(handle);
            return true;
        }

        ret = nvs_entry_next(&it);
    }

    nvs_release_iterator(it);
    nvs_close(handle);
    return false;
}

static bool app_get_myname(char *name, size_t name_size)
{
    nvs_handle_t handle = 0;
    esp_err_t ret = nvs_open(MYNAME_NAMESPACE, NVS_READONLY, &handle);
    if (ret != ESP_OK) {
        return false;
    }

    ret = nvs_get_str(handle, MYNAME_KEY, name, &name_size);
    nvs_close(handle);
    return ret == ESP_OK;
}

static void app_update_last_peer_mac(const uint8_t *src_addr)
{
    if (src_addr && !ESPNOW_ADDR_IS_EMPTY(src_addr)) {
        memcpy(s_last_peer_mac, src_addr, sizeof(s_last_peer_mac));
    }
}

static bool app_has_last_peer_mac(void)
{
    return !ESPNOW_ADDR_IS_EMPTY(s_last_peer_mac);
}

static esp_err_t app_store_alias(const char *name, const char *mac_str)
{
    if (strlen(name) > NVS_KEY_NAME_MAX_SIZE - 1) {
        return ESP_ERR_INVALID_ARG;
    }

    nvs_handle_t handle = 0;
    esp_err_t ret = nvs_open(ALIAS_NAMESPACE, NVS_READWRITE, &handle);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = nvs_set_str(handle, name, mac_str);
    if (ret == ESP_OK) {
        ret = nvs_commit(handle);
    }
    nvs_close(handle);
    return ret;
}

static esp_err_t app_send_broadcast(const char *payload, size_t payload_len)
{
    espnow_addr_t dest_addr;
    memcpy(dest_addr, ESPNOW_ADDR_BROADCAST, sizeof(dest_addr));

    espnow_frame_head_t frame_head = {
        .retransmit_count = CONFIG_RETRY_NUM,
        .broadcast = true,
    };

    return espnow_send(ESPNOW_DATA_TYPE_DATA, dest_addr, payload, payload_len, &frame_head, portMAX_DELAY);
}

static int app_whois_cmd(int argc, char **argv)
{
    if (argc != 2) {
        printf("Usage: whois <namestring>\n");
        return ESP_ERR_INVALID_ARG;
    }

    char payload[ESPNOW_DATA_LEN + 1] = {0};
    int payload_len = snprintf(payload, sizeof(payload), "whois %s", argv[1]);
    if (payload_len < 0 || payload_len >= (int)sizeof(payload)) {
        printf("Payload too long\n");
        return ESP_ERR_INVALID_SIZE;
    }

    esp_err_t ret = app_send_broadcast(payload, payload_len);
    if (ret != ESP_OK) {
        printf("<%s> espnow_send\n", esp_err_to_name(ret));
        return ret;
    }

    printf("Broadcast: %s\n", payload);
    return ESP_OK;
}

static int app_resp_cmd(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: resp <string>\n");
        return ESP_ERR_INVALID_ARG;
    }

    if (!app_has_last_peer_mac()) {
        printf("No peer MAC recorded yet, cannot send resp\n");
        return ESP_ERR_NOT_FOUND;
    }

    char payload[ESPNOW_DATA_LEN + 1] = {0};
    size_t payload_len = 0;
    for (int i = 1; i < argc; i++) {
        int written = snprintf(payload + payload_len, sizeof(payload) - payload_len,
                               "%s%s", i == 1 ? "" : " ", argv[i]);
        if (written < 0 || (size_t)written >= sizeof(payload) - payload_len) {
            printf("Payload too long: max %u bytes\n", (unsigned int)ESPNOW_DATA_LEN);
            return ESP_ERR_INVALID_SIZE;
        }
        payload_len += written;
    }

    espnow_frame_head_t frame_head = {
        .retransmit_count = CONFIG_RETRY_NUM,
        .broadcast = false,
    };

    esp_err_t ret = espnow_add_peer(s_last_peer_mac, NULL);
    if (ret != ESP_OK) {
        printf("<%s> espnow_add_peer, dest: " MACSTR "\n", esp_err_to_name(ret), MAC2STR(s_last_peer_mac));
        return ret;
    }

    ret = espnow_send(ESPNOW_DATA_TYPE_DATA, s_last_peer_mac, payload, payload_len, &frame_head, portMAX_DELAY);
    if (ret != ESP_OK) {
        printf("<%s> espnow_send\n", esp_err_to_name(ret));
        return ret;
    }

    printf("resp send, dest: " MACSTR ", size: %u, data: %.*s\n",
           MAC2STR(s_last_peer_mac), (unsigned int)payload_len, (int)payload_len, payload);
    return ESP_OK;
}

static int app_send_cmd(int argc, char **argv)
{
    if (argc < 3) {
        printf("Usage: send <mac_address|alias> <string>\n");
        return ESP_ERR_INVALID_ARG;
    }

    char mac_str[18] = {0};
    if (app_is_mac_address(argv[1])) {
        strlcpy(mac_str, argv[1], sizeof(mac_str));
    } else {
        esp_err_t ret = app_alias_get(argv[1], mac_str, sizeof(mac_str));
        if (ret == ESP_ERR_NVS_NOT_FOUND) {
            printf("Alias not found: %s\n", argv[1]);
            return ret;
        } else if (ret != ESP_OK) {
            printf("<%s> alias lookup\n", esp_err_to_name(ret));
            return ret;
        }
    }

    espnow_addr_t dest_addr = {0};
    if (!espnow_mac_str2hex(mac_str, dest_addr)) {
        printf("Invalid MAC address: %s\n", mac_str);
        return ESP_ERR_INVALID_ARG;
    }

    // Build full payload, converting escaped "\\n" to real newline characters.
    // Use a temporary buffer larger than a single ESP-NOW packet; it will be split later.
    char full_payload[ESPNOW_DATA_LEN * 4 + 1] = {0};
    size_t full_len = 0;
    for (int i = 2; i < argc; i++) {
        const char *src = argv[i];
        while (*src) {
            if (src[0] == '\\' && src[1] == 'n') {
                // escaped newline => actual newline
                if (full_len >= sizeof(full_payload) - 1) goto overflow;
                full_payload[full_len++] = '\n';
                src += 2;
                continue;
            }
            if (full_len >= sizeof(full_payload) - 1) goto overflow;
            full_payload[full_len++] = *src++;
        }
        // add space between arguments (except after the last one)
        if (i < argc - 1) {
            if (full_len >= sizeof(full_payload) - 1) goto overflow;
            full_payload[full_len++] = ' ';
        }
    }
    full_payload[full_len] = '\0';

    // Split into ESP-NOW packets of maximum ESPNOW_DATA_LEN bytes.
    size_t offset = 0;
    espnow_frame_head_t frame_head = {
        .retransmit_count = CONFIG_RETRY_NUM,
        .broadcast = false,
    };
    // Ensure peer is added once.
    esp_err_t ret = espnow_add_peer(dest_addr, NULL);
    if (ret != ESP_OK) {
        printf("<%s> espnow_add_peer, dest: " MACSTR "\n", esp_err_to_name(ret), MAC2STR(dest_addr));
        return ret;
    }
    while (offset < full_len) {
        size_t chunk_len = full_len - offset;
        if (chunk_len > ESPNOW_DATA_LEN) chunk_len = ESPNOW_DATA_LEN;
        ret = espnow_send(ESPNOW_DATA_TYPE_DATA, dest_addr, (uint8_t *)full_payload + offset, chunk_len, &frame_head, portMAX_DELAY);
        if (ret != ESP_OK) {
            printf("<%s> espnow_send (offset %zu)\n", esp_err_to_name(ret), offset);
            return ret;
        }
        offset += chunk_len;
    }

    printf("espnow_send, count: %" PRIu32 ", dest: " MACSTR ", size: %u, data: %.*s\n",
           s_send_count++, MAC2STR(dest_addr), (unsigned int)full_len, (int)full_len, full_payload);
    return ESP_OK;

overflow:
    printf("Payload too long: max %u bytes\n", (unsigned int)ESPNOW_DATA_LEN);
    return ESP_ERR_INVALID_SIZE;
}

static int app_alias_cmd(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: alias set <name> <mac> | alias list | alias del <name> (name max 15 chars)\n");
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(argv[1], "set") == 0) {
        if (argc != 4) {
            printf("Usage: alias set <name> <mac> (name max 15 chars)\n");
            return ESP_ERR_INVALID_ARG;
        }

        if (strlen(argv[2]) > NVS_KEY_NAME_MAX_SIZE - 1) {
            printf("Alias name too long: max %u chars\n", (unsigned int)(NVS_KEY_NAME_MAX_SIZE - 1));
            return ESP_ERR_INVALID_ARG;
        }

        espnow_addr_t addr = {0};
        if (!espnow_mac_str2hex(argv[3], addr)) {
            printf("Invalid MAC address: %s\n", argv[3]);
            return ESP_ERR_INVALID_ARG;
        }

        char mac_str[18] = {0};
        snprintf(mac_str, sizeof(mac_str), MACSTR, MAC2STR(addr));

        nvs_handle_t handle = 0;
        esp_err_t ret = nvs_open(ALIAS_NAMESPACE, NVS_READWRITE, &handle);
        if (ret != ESP_OK) {
            printf("<%s> nvs_open\n", esp_err_to_name(ret));
            return ret;
        }

        ret = nvs_set_str(handle, argv[2], mac_str);
        if (ret == ESP_OK) {
            ret = nvs_commit(handle);
        }
        nvs_close(handle);

        if (ret != ESP_OK) {
            printf("<%s> alias set\n", esp_err_to_name(ret));
            return ret;
        }

        printf("%s: %s\n", argv[2], mac_str);
        return ESP_OK;
    }

    if (strcmp(argv[1], "list") == 0) {
        if (argc != 2) {
            printf("Usage: alias list\n");
            return ESP_ERR_INVALID_ARG;
        }

        nvs_handle_t handle = 0;
        esp_err_t ret = nvs_open(ALIAS_NAMESPACE, NVS_READONLY, &handle);
        if (ret == ESP_ERR_NVS_NOT_FOUND) {
            printf("No aliases\n");
            return ESP_OK;
        } else if (ret != ESP_OK) {
            printf("<%s> nvs_open\n", esp_err_to_name(ret));
            return ret;
        }

        nvs_iterator_t it = NULL;
        ret = nvs_entry_find_in_handle(handle, NVS_TYPE_STR, &it);
        if (ret == ESP_ERR_NVS_NOT_FOUND) {
            printf("No aliases\n");
            nvs_close(handle);
            return ESP_OK;
        } else if (ret != ESP_OK) {
            printf("<%s> alias list\n", esp_err_to_name(ret));
            nvs_close(handle);
            return ret;
        }

        while (ret == ESP_OK) {
            nvs_entry_info_t info = {0};
            nvs_entry_info(it, &info);

            char mac_str[18] = {0};
            size_t mac_str_size = sizeof(mac_str);
            esp_err_t get_ret = nvs_get_str(handle, info.key, mac_str, &mac_str_size);
            if (get_ret == ESP_OK) {
                printf("%s: %s\n", info.key, mac_str);
            }

            ret = nvs_entry_next(&it);
        }

        nvs_release_iterator(it);
        nvs_close(handle);
        return ESP_OK;
    }

    if (strcmp(argv[1], "del") == 0) {
        if (argc != 3) {
            printf("Usage: alias del <name> (name max 15 chars)\n");
            return ESP_ERR_INVALID_ARG;
        }

        nvs_handle_t handle = 0;
        esp_err_t ret = nvs_open(ALIAS_NAMESPACE, NVS_READWRITE, &handle);
        if (ret != ESP_OK) {
            printf("<%s> nvs_open\n", esp_err_to_name(ret));
            return ret;
        }

        ret = nvs_erase_key(handle, argv[2]);
        if (ret == ESP_OK) {
            ret = nvs_commit(handle);
        }
        nvs_close(handle);

        if (ret == ESP_ERR_NVS_NOT_FOUND) {
            printf("Alias not found: %s\n", argv[2]);
            return ret;
        } else if (ret != ESP_OK) {
            printf("<%s> alias del\n", esp_err_to_name(ret));
            return ret;
        }

        printf("Deleted alias: %s\n", argv[2]);
        return ESP_OK;
    }

    printf("Usage: alias set <name> <mac> | alias list | alias del <name> (name max 15 chars)\n");
    return ESP_ERR_INVALID_ARG;
}

static int app_showmac_cmd(int argc, char **argv)
{
    uint8_t mac[6] = {0};
    esp_err_t ret = esp_wifi_get_mac(WIFI_IF_STA, mac);

    if (ret != ESP_OK) {
        printf("<%s> esp_wifi_get_mac\n", esp_err_to_name(ret));
        return ret;
    }

    printf("Local MAC: " MACSTR "\n", MAC2STR(mac));

    return ESP_OK;
}

static int app_myname_cmd(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage: myname set <namestring> | myname show | myname del\n");
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(argv[1], "set") == 0) {
        if (argc != 3) {
            printf("Usage: myname set <namestring>\n");
            return ESP_ERR_INVALID_ARG;
        }

        nvs_handle_t handle = 0;
        esp_err_t ret = nvs_open(MYNAME_NAMESPACE, NVS_READWRITE, &handle);
        if (ret != ESP_OK) {
            printf("<%s> nvs_open\n", esp_err_to_name(ret));
            return ret;
        }

        ret = nvs_set_str(handle, MYNAME_KEY, argv[2]);
        if (ret == ESP_OK) {
            ret = nvs_commit(handle);
        }
        nvs_close(handle);

        if (ret != ESP_OK) {
            printf("<%s> myname set\n", esp_err_to_name(ret));
            return ret;
        }

        printf("myname: %s\n", argv[2]);
        return ESP_OK;
    }

    if (strcmp(argv[1], "show") == 0) {
        if (argc != 2) {
            printf("Usage: myname show\n");
            return ESP_ERR_INVALID_ARG;
        }

        nvs_handle_t handle = 0;
        esp_err_t ret = nvs_open(MYNAME_NAMESPACE, NVS_READONLY, &handle);
        if (ret == ESP_ERR_NVS_NOT_FOUND) {
            printf("myname not set\n");
            return ESP_OK;
        } else if (ret != ESP_OK) {
            printf("<%s> nvs_open\n", esp_err_to_name(ret));
            return ret;
        }

        size_t name_size = 0;
        ret = nvs_get_str(handle, MYNAME_KEY, NULL, &name_size);
        if (ret == ESP_OK) {
            char *name = ESP_CALLOC(1, name_size);
            if (!name) {
                nvs_close(handle);
                printf("No memory for myname\n");
                return ESP_ERR_NO_MEM;
            }

            ret = nvs_get_str(handle, MYNAME_KEY, name, &name_size);
            if (ret == ESP_OK) {
                printf("myname: %s\n", name);
            }
            ESP_FREE(name);
        }
        nvs_close(handle);

        if (ret == ESP_ERR_NVS_NOT_FOUND) {
            printf("myname not set\n");
            return ESP_OK;
        } else if (ret != ESP_OK) {
            printf("<%s> myname show\n", esp_err_to_name(ret));
            return ret;
        }

        return ESP_OK;
    }

    if (strcmp(argv[1], "del") == 0) {
        if (argc != 2) {
            printf("Usage: myname del\n");
            return ESP_ERR_INVALID_ARG;
        }

        nvs_handle_t handle = 0;
        esp_err_t ret = nvs_open(MYNAME_NAMESPACE, NVS_READWRITE, &handle);
        if (ret != ESP_OK) {
            printf("<%s> nvs_open\n", esp_err_to_name(ret));
            return ret;
        }

        ret = nvs_erase_key(handle, MYNAME_KEY);
        if (ret == ESP_OK) {
            ret = nvs_commit(handle);
        }
        nvs_close(handle);

        if (ret == ESP_ERR_NVS_NOT_FOUND) {
            printf("myname not set\n");
            return ESP_OK;
        } else if (ret != ESP_OK) {
            printf("<%s> myname del\n", esp_err_to_name(ret));
            return ret;
        }

        printf("Deleted myname\n");
        return ESP_OK;
    }

    printf("Usage: myname set <namestring> | myname show | myname del\n");
    return ESP_ERR_INVALID_ARG;
}

static void app_console_register_commands(void)
{
    const esp_console_cmd_t send_cmd = {
        .command = "send",
        .help = "Send ESP-NOW data to a peer MAC or alias",
        .hint = "<mac_address|alias> <string>",
        .func = &app_send_cmd,
    };

    const esp_console_cmd_t resp_cmd = {
        .command = "resp",
        .help = "Reply to the last received peer MAC",
        .hint = "<string>",
        .func = &app_resp_cmd,
    };

    const esp_console_cmd_t whois_cmd = {
        .command = "whois",
        .help = "Broadcast whois query to discover a named device",
        .hint = "<namestring>",
        .func = &app_whois_cmd,
    };

    const esp_console_cmd_t showmac_cmd = {
        .command = "showmac",
        .help = "Show local STA MAC address",
        .hint = NULL,
        .func = &app_showmac_cmd,
    };

    const esp_console_cmd_t alias_cmd = {
        .command = "alias",
        .help = "Manage MAC aliases in flash; name max 15 chars",
        .hint = "set <name> <mac> | list | del <name>",
        .func = &app_alias_cmd,
    };

    const esp_console_cmd_t myname_cmd = {
        .command = "myname",
        .help = "Manage local name in flash",
        .hint = "set <namestring> | show | del",
        .func = &app_myname_cmd,
    };

    ESP_ERROR_CHECK(esp_console_cmd_register(&send_cmd));
    ESP_ERROR_CHECK(esp_console_cmd_register(&resp_cmd));
    ESP_ERROR_CHECK(esp_console_cmd_register(&whois_cmd));
    ESP_ERROR_CHECK(esp_console_cmd_register(&showmac_cmd));
    ESP_ERROR_CHECK(esp_console_cmd_register(&alias_cmd));
    ESP_ERROR_CHECK(esp_console_cmd_register(&myname_cmd));
    ESP_ERROR_CHECK(esp_console_register_help_command());
}

static void app_console_start(void)
{
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "espnow>";

    esp_console_dev_uart_config_t hw_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(esp_console_new_repl_uart(&hw_config, &repl_config, &repl));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}

static void app_wifi_init()
{
    esp_event_loop_create_default();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_start());
}

static esp_err_t app_handle_whois_query(uint8_t *src_addr, const char *namestring)
{
    char myname[NVS_KEY_NAME_MAX_SIZE] = {0};
    if (!app_get_myname(myname, sizeof(myname))) {
        return ESP_OK;
    }

    if (strcmp(myname, namestring) != 0) {
        return ESP_OK;
    }

    uint8_t mac[6] = {0};
    esp_err_t ret = esp_wifi_get_mac(WIFI_IF_STA, mac);
    if (ret != ESP_OK) {
        printf("<%s> esp_wifi_get_mac\n", esp_err_to_name(ret));
        return ret;
    }

    char mac_str[18] = {0};
    snprintf(mac_str, sizeof(mac_str), MACSTR, MAC2STR(mac));

    char reply[ESPNOW_DATA_LEN + 1] = {0};
    int reply_len = snprintf(reply, sizeof(reply), "iam %s %s", namestring, mac_str);
    if (reply_len < 0 || reply_len >= (int)sizeof(reply)) {
        return ESP_ERR_INVALID_SIZE;
    }

    espnow_addr_t dest_addr = {0};
    memcpy(dest_addr, src_addr, sizeof(dest_addr));
    ret = espnow_add_peer(dest_addr, NULL);
    if (ret != ESP_OK) {
        printf("<%s> espnow_add_peer\n", esp_err_to_name(ret));
        return ret;
    }

    espnow_frame_head_t frame_head = {
        .retransmit_count = CONFIG_RETRY_NUM,
        .broadcast = false,
    };

    ret = espnow_send(ESPNOW_DATA_TYPE_DATA, dest_addr, reply, reply_len, &frame_head, portMAX_DELAY);
    if (ret != ESP_OK) {
        printf("<%s> espnow_send\n", esp_err_to_name(ret));
        return ret;
    }

    printf("Received broadcast: whois %s\n", namestring);
    printf("Replied: iam %s %s\n", namestring, mac_str);

    return ESP_OK;
}

static esp_err_t app_handle_iam_reply(uint8_t *src_addr, const char *payload)
{
    char namestring[NVS_KEY_NAME_MAX_SIZE] = {0};
    char mac_str[18] = {0};

    int matched = sscanf(payload, "iam %15s %17s", namestring, mac_str);
    if (matched != 2) {
        return ESP_OK;
    }

    printf("Received: iam %s %s\n", namestring, mac_str);

    esp_err_t ret = app_store_alias(namestring, mac_str);
    if (ret != ESP_OK) {
        printf("<%s> store alias\n", esp_err_to_name(ret));
        return ret;
    }

    printf("Saved alias: %s -> %s\n", namestring, mac_str);
    return ESP_OK;
}

static esp_err_t app_handle_espnow_data(uint8_t *src_addr, void *data,
                                       size_t size, wifi_pkt_rx_ctrl_t *rx_ctrl)
{
    ESP_PARAM_CHECK(src_addr);
    ESP_PARAM_CHECK(data);
    ESP_PARAM_CHECK(size);
    ESP_PARAM_CHECK(rx_ctrl);

    app_update_last_peer_mac(src_addr);

    size_t payload_len = size < ESPNOW_DATA_LEN ? size : ESPNOW_DATA_LEN;
    char payload[ESPNOW_DATA_LEN + 1] = {0};
    memcpy(payload, data, payload_len);
    payload[payload_len] = '\0';

    if (strncmp(payload, "whois ", 6) == 0) {
        const char *namestring = payload + 6;
        return app_handle_whois_query(src_addr, namestring);
    }

    if (strncmp(payload, "iam ", 4) == 0) {
        return app_handle_iam_reply(src_addr, payload);
    }

    char alias_name[NVS_KEY_NAME_MAX_SIZE] = {0};
    if (app_alias_find_by_mac(src_addr, alias_name, sizeof(alias_name))) {
        printf("[%s]: %.*s\n", alias_name, (int)payload_len, payload);
    } else {
        printf("[" MACSTR "]: %.*s\n", MAC2STR(src_addr), (int)payload_len, payload);
    }

    return ESP_OK;
}

void app_main()
{
    espnow_storage_init();

    app_wifi_init();

    espnow_config_t espnow_config = ESPNOW_INIT_CONFIG_DEFAULT();
    espnow_init(&espnow_config);

    espnow_set_config_for_data_type(ESPNOW_DATA_TYPE_DATA, true, app_handle_espnow_data);

    app_console_register_commands();
    app_console_start();
}
