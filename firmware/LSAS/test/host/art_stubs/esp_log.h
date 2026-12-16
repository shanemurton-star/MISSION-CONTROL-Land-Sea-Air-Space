#pragma once
void art_test_log(const char *, const char *, ...);
#define ESP_LOGI(...) art_test_log(__VA_ARGS__)
#define ESP_LOGW(...) art_test_log(__VA_ARGS__)
