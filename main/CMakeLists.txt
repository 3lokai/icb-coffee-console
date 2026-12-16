idf_component_register(SRCS "ascii_fold.c" "bag_picker.c" "bags.c" "bag_usage.c" "bag_usage_store.c" "assets.c" "audio.c" "battery.c" "brand.c" "brew.c" "brew_ui.c" "brew_records.c" "brewer_visuals.c" "clock.c" "connect_ui.c" "coffee_collection.c" "icb_account.c" "display_ui.c"
                            "fonts/icb_clock_180.c" "fonts/icb_title_36.c" "fonts/icb_ui_48.c" "fonts/icb_ui_28.c" "fonts/icb_small_20.c"
                            "flow.c" "push.c" "recipe_json.c" "recipe_store.c" "recipes.c" "scale_protocols.c" "scale.c" "network_test.c" "main.c" "sd_test.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_psram esp_timer spi_flash
                                     waveshare__esp32_s3_touch_lcd_4_3c fatfs sdmmc esp_driver_sdmmc
                                     esp_wifi esp_netif esp_event nvs_flash espressif__esp_codec_dev bt
                                     esp_http_server esp_http_client mbedtls app_update esp_app_format espressif__cjson esp_hw_support)

# Push password for Wi-Fi updates (docs/ota.md). Kept out of Git in secrets/.
idf_build_get_property(project_dir PROJECT_DIR)
set(push_token_file "${project_dir}/secrets/push_token")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${push_token_file}")
# Developer builds only (CONFIG_COFFEE_DEV_PUSH, off by default): client builds have no push server.
if(NOT CONFIG_COFFEE_DEV_PUSH)
    message(STATUS "COFFEE_DEV_PUSH off: no Wi-Fi push server")
elseif(EXISTS "${push_token_file}")
    file(READ "${push_token_file}" push_token)
    string(STRIP "${push_token}" push_token)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PUSH_TOKEN="${push_token}")
else()
    message(FATAL_ERROR "COFFEE_DEV_PUSH is on but secrets/push_token is missing (docs/ota.md)")
endif()
