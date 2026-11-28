idf_component_register(
  SRCS "app_main.cpp" "line_parser.cpp" "meter_view.cpp"
  INCLUDE_DIRS "."
  REQUIRES driver esp_timer)
