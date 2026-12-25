target_sources(
  ncore
  PRIVATE "application.cpp"
          "foundation/asan_leaks.cpp"
          "foundation/memory.cpp"
          "object/object.cpp"
		  "filesystem/file.cpp"
          "filesystem/filesystem.cpp"
		  "filesystem/path.cpp"
          "backends/diligent/diligent_allocator.h"
          "backends/diligent/diligent_type_helpers.h"
          "backends/diligent/diligent_type_helpers.cpp"
          "backends/diligent/gfx_diligent.h"
          "backends/diligent/gfx_diligent.cpp"
          "backends/flecs/flecs_helpers.h"
          "backends/nflibs/sjson_document.h"
          "backends/nflibs/sjson_document.cpp"
          "backends/physfs/physfs_utils.h"
          "backends/sdl/sdl_type_helpers.h"
          "backends/sdl/sdl_render_device.h"
          "runtime/ecs/ecs_world.cpp"
          "runtime/ecs/ecs_system.cpp"
          "runtime/ecs/ecs_query.cpp"
          "runtime/ecs/ecs_entity_builder.cpp"
          "runtime/resources/audio_clip.cpp"
          "runtime/resources/environment_map.cpp"
          "runtime/resources/font.cpp"
          "runtime/resources/image.cpp"
          "runtime/resources/material.cpp"
          "runtime/resources/mesh.cpp"
          "runtime/resources/service_helpers.h"
          "runtime/resources/shader.cpp"
          "runtime/components.cpp"
          "runtime/job_scheduler.h"
          "runtime/node.cpp"
          "runtime/register_base_types.cpp"
          "runtime/scene.cpp"
          "runtime/scene_plugins.h"
          "runtime/scene_plugins.cpp"
          "services/servicedb.cpp"
          "services/audio/audio_service.cpp"
          "services/events/event_bus.cpp"
          "services/io/binary_serialization.cpp"
          "services/io/input_service.cpp"
          "services/io/text_serialization.cpp"
          "services/io/serialization_common.cpp"
          "services/io/resource.cpp"
          "services/io/resource_factory.cpp"
          "services/io/resource_format_binary.cpp"
          "services/io/resource_loader.cpp"
          "services/io/resource_saver.cpp"
          "services/video/renderer/canvas_renderer.h"
          "services/video/renderer/canvas_renderer.cpp"
          "services/video/renderer/render_storage.h"
          "services/video/renderer/render_storage.cpp"
          "services/video/renderer/spatial_renderer.h"
          "services/video/renderer/spatial_renderer.cpp"
          "services/video/renderer/post_renderer.h"
          "services/video/renderer/post_renderer.cpp"
          "services/video/renderer/vertex_format.cpp"
          "services/video/renderer.h"
          "services/video/renderer.cpp"
          "services/video/render_service.cpp"
          "services/video/window_service.cpp"
		  "shaders/shader_lib.cpp"
          "structs/aabb.cpp"
          "structs/color.cpp"
          "structs/matrix.cpp"
          "structs/quaternion.cpp"
          "structs/rid.cpp"
          "structs/vector.cpp"
          "types/classinfo.cpp"
          "types/typeinfo.cpp"
          "types/types.cpp"
          "types/typedb.cpp"
          "types/variant.cpp"
          "types/variant_bind.cpp"
          "types/variant_parser.cpp"
          "utils/logger/formatter.h"
          "utils/logger/formatter.cpp"
          "utils/logger/log_api.cpp"
          "utils/logger/log_channel.h"
          "utils/logger/log_channel.cpp"
          "utils/logger/logger.h"
          "utils/logger/logger.cpp"
          "utils/logger/sink.h"
          "utils/logger/sink.cpp"
          "utils/assert.cpp"
          "utils/command_line_parser.cpp"
          "utils/config.cpp"
          "utils/error_mapper.cpp"
          "utils/four_cc.cpp"
          "utils/profiler.h")

target_include_directories(ncore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# target_compile_definitions(ncore PRIVATE
# NC_SHADER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders" )
#
# set(SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders) set(SHADER_OUT
# ${CMAKE_CURRENT_BINARY_DIR}/generated/shaders)
#
# find_program( SLANGC NAMES slangc PATHS "$ENV{VULKAN_SDK}/Bin" NO_DEFAULT_PATH
# REQUIRED)
#
# set(BUILTIN_SHADERS ${SHADER_DIR}/sprite.vert.slang
# ${SHADER_DIR}/sprite.frag.slang ${SHADER_DIR}/sprite_gamma.frag.slang)
#
# foreach(SOURCE ${BUILTIN_SHADERS}) get_filename_component(FILE_NAME ${SOURCE}
# NAME_WLE) string(REGEX REPLACE "\\." "_" SAFE_NAME "${FILE_NAME}")
# string(TOUPPER "${SAFE_NAME}" VAR_NAME) set(C_OUT
# ${SHADER_OUT}/${FILE_NAME}.h)
#
# add_custom_command( OUTPUT ${C_OUT} COMMAND ${SLANGC} ${SOURCE} -target spirv
# -matrix-layout-column-major -source-embed-style u32 -source-embed-name
# ${VAR_NAME}_SPIRV -o ${C_OUT} DEPENDS ${SOURCE} ${SLANGC} COMMENT "Compiling
# built-in shader: ${FILE_NAME}") list(APPEND C_HEADERS ${C_OUT}) endforeach()
#
# set(COMBINE_OUT ${SHADER_OUT}/combined.h) string(REPLACE ";" " " C_HEADERS_STR
# "${C_HEADERS}") add_custom_command( OUTPUT ${COMBINE_OUT} COMMAND
# ${CMAKE_COMMAND} -DC_HEADERS="${C_HEADERS_STR}" -DOUTPUT="${COMBINE_OUT}" -P
# ${CMAKE_CURRENT_SOURCE_DIR}/assets/cmake/CombineShaders.cmake DEPENDS
# ${C_HEADERS} COMMENT "Combining shader headers")
#
# add_custom_target(CompileShaders ALL DEPENDS ${COMBINE_OUT})
#
# target_include_directories(ncore PRIVATE
# ${CMAKE_CURRENT_BINARY_DIR}/generated) add_dependencies(ncore CompileShaders)
