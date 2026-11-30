idf_component_register(SRCS "ascii_fold.c" "assets.c" "audio.c" "battery.c" "brand.c" "brew.c" "brew_ui.c" "brew_records.c" "brewer_visuals.c" "clock.c" "connect_ui.c" "coffee_collection.c" "icb_account.c" "display_ui.c"
                            "flow.c" "push.c" "recipe_json.c" "recipe_store.c" "recipes.c" "scale.c" "network_test.c" "main.c" "sd_test.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES esp_psram esp_timer spi_flash
                                     waveshare__esp32_s3_touch_lcd_4_3c fatfs sdmmc esp_driver_sdmmc
                                     esp_wifi esp_netif esp_event nvs_flash espressif__esp_codec_dev bt
                                     esp_http_server esp_http_client mbedtls app_update esp_app_format espressif__cjson esp_hw_support)

# No PUSH_TOKEN: USB-only preview.
option(ICB_ENABLE_ACCOUNT "Enable experimental ICB account UI" OFF)
if(ICB_ENABLE_ACCOUNT)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ICB_ENABLE_ACCOUNT=1)
endif()
