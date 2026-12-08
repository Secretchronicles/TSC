if (USE_SYSTEM_PODPARSER)
  find_package(PodParser REQUIRED)
  set(PodParser_LIBRARIES PodParser::PodParser)
else()
  message("-- Building pod-cpp statically")
  add_library(podparser STATIC
    "${TSC_SOURCE_DIR}/../pod-parser/pod.cpp"
    "${TSC_SOURCE_DIR}/../pod-parser/pod.hpp")

  set(PodParser_LIBRARIES podparser)
  target_include_directories(podparser PUBLIC "${TSC_SOURCE_DIR}/../pod-parser")
endif()
