/*
 * The readable routines, and the shadow harness that proves them.
 *
 * DAH_READABLE=off     (default) the lifted code runs, nothing here is used
 * DAH_READABLE=shadow  every call runs the readable version AND the lifted one on
 *                      the same entry state, compares them, and keeps the lifted
 *                      result -- the game's behaviour is unchanged
 * DAH_READABLE=on      the readable version replaces the lifted one
 * DAH_READABLE=shadow-all
 *                      same, but the memory comparison snapshots the whole
 *                      mapped guest memory instead of the declared ranges, for
 *                      routines that cannot enumerate what their callees touch.
 *                      Expensive: budgeted by DAH_READABLE_SNAP_CALLS (default 200)
 *                      and single-threaded at a time.
 * DAH_READABLE_ONLY=va,va,...   restrict to these routines (hex VAs)
 * DAH_READABLE_BREAK=va         self-test: corrupt that routine's readable result
 *                               (eax, ST0 or its first written byte), which the
 *                               comparison must report
 *
 * What is compared is what the calling convention makes observable: eax for an
 * integer result, ST0 and the x87 stack depth for a float result, the
 * callee-saved registers (ebx esi edi ebp), esp, and the guest memory the
 * routine declares it may write (ReadableRoutine.writes) plus the argument area
 * of the stack. ecx, edx and the flags are scratch under every convention the
 * title uses and are not compared.
 *
 * Known limits (docs/readable-c-plan.md): a write outside the declared ranges is
 * not detected here (replay detects it: VERDICT=UNDECLARED, src/readable/replay.c), and another guest thread writing those ranges between the two
 * runs would be undone by the restore.
 *
 * Output: "[READABLE]" lines -- a mismatch report (first few per routine, with
 * the entry registers and both results) and a per-routine summary every 30 s and
 * at exit, which tools/routine_status.py reads.
 */
#include "readable.h"

#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/mman.h>
#include <unistd.h>
#endif
#include <time.h>

/* The lifted reference versions. */
void sub_000D54A0(void);
void sub_000D4260(void);
void sub_000D4290(void);
void sub_000D42C0(void);
void sub_000AB800(void); void rng_glue_cloud_piece_start(void); int rng_writes_cloud_piece_start(GuestRange *, int);
void sub_000D4300(void);
void sub_000D4350(void);
void sub_0010E290(void);
void sub_00095640(void); void hash_glue_find_address(void);
void sub_000E3430(void); void resources_glue_object_share(void); int resources_writes_object_share(GuestRange *, int); int resources_writes_decline(GuestRange *, int);
void sub_000E3500(void); void resources_glue_object_get(void);
void sub_000E3330(void); void resources_glue_made_table_clear(void);
void sub_000E24F0(void); void resources_glue_scene_node_load(void);
void sub_000E7860(void); void resources_glue_placed_list_load(void);
void sub_000F59E0(void); void resources_glue_model_in_node_load(void);
void sub_000F3A20(void); void resources_glue_material_model_load(void);
void sub_000F39B0(void); void resources_glue_material_model_destroy(void);
void sub_000F0750(void); void resources_glue_ground_load(void);
void sub_000E8C40(void); void resources_glue_plant_patch_load(void);
void sub_000F0CE0(void); void resources_glue_skin_data_ready(void);
void sub_000F07F0(void); void resources_glue_ground_data_ready(void);
void sub_000E6DF0(void); void resources_glue_mesh_data_ready(void);
void sub_000F38C0(void); void resources_glue_pair_user_load(void);
void sub_000E3390(void); void resources_glue_object_maker_empty(void);
void sub_000E3080(void); void resources_glue_object_sets_keep(void); int resources_writes_object_sets_keep(GuestRange *, int);
void sub_000E3200(void); void resources_glue_object_sets_forget(void);
void sub_000E3540(void); void resources_glue_object_make(void);
void sub_000E3650(void); void resources_glue_shared_object_copy(void); int resources_writes_shared_object_copy(GuestRange *, int);
void sub_000E8BD0(void); void resources_glue_plants_buffers_make(void); int resources_writes_plants_buffers_make(GuestRange *, int);
void sub_000E6AC0(void); void resources_glue_mesh_buffers_make(void);
void sub_000E3320(void); void resources_glue_object_state_copy(void);
void sub_000F0900(void); void resources_glue_boned_model_make_state(void);
void sub_000F3990(void); void resources_glue_simple_model_make_state(void);
void sub_000F81E0(void); void resources_glue_kept_resource_find(void); int resources_writes_kept_resource_find(GuestRange *, int);
void sub_001000C0(void); void resources_glue_material_set_by_name(void);
void sub_0010F040(void); void resources_glue_track_set_curves(void); int resources_writes_track_set_curves(GuestRange *, int);
void sub_00063E30(void); void hash_glue_placement_record_of(void); int hash_writes_placement_record_of(GuestRange *, int);
void sub_000D4160(void);
void sub_00133F50(void);
void sub_0019E6E0(void);
void sub_001A1690(void);
void sub_000950C0(void);
void sub_001AE890(void); void small_glue_init_scaled_a(void); int small_writes_init_scaled_a(GuestRange *, int);
void sub_001AE8B0(void); void small_glue_init_scaled_b(void); int small_writes_init_scaled_b(GuestRange *, int);
void sub_001AF470(void); void small_glue_init_cos_a(void); int small_writes_init_cos_a(GuestRange *, int);
void sub_001AF480(void); void small_glue_init_cos_b(void); int small_writes_init_cos_b(GuestRange *, int);
void sub_001AE330(void); void small_glue_init_class_a(void); int small_writes_init_class_a(GuestRange *, int);
void sub_001AE4B0(void); void small_glue_init_class_b(void); int small_writes_init_class_b(GuestRange *, int);
void sub_001AE6F0(void); void small_glue_init_class_c(void); int small_writes_init_class_c(GuestRange *, int);
void sub_001AE720(void); void small_glue_init_class_d(void); int small_writes_init_class_d(GuestRange *, int);
void sub_001AE760(void); void small_glue_init_class_e(void); int small_writes_init_class_e(GuestRange *, int);
void sub_001AE7A0(void); void small_glue_init_class_f(void); int small_writes_init_class_f(GuestRange *, int);
void sub_001AE7F0(void); void small_glue_init_class_g(void); int small_writes_init_class_g(GuestRange *, int);
void sub_001AE850(void); void small_glue_init_class_h(void); int small_writes_init_class_h(GuestRange *, int);
void sub_001AE430(void); void small_glue_init_floats_a(void); int small_writes_init_floats_a(GuestRange *, int);
void sub_001AE530(void); void small_glue_init_floats_b(void); int small_writes_init_floats_b(GuestRange *, int);
void sub_001AE8D0(void); void small_glue_init_ptrs_a(void); int small_writes_init_ptrs_a(GuestRange *, int);
void sub_001AE900(void); void small_glue_init_ptrs_b(void); int small_writes_init_ptrs_b(GuestRange *, int);
void sub_001AE930(void); void small_glue_init_ptrs_c(void); int small_writes_init_ptrs_c(GuestRange *, int);
void sub_001AE960(void); void small_glue_init_ptrs_d(void); int small_writes_init_ptrs_d(GuestRange *, int);
void sub_001AE990(void); void small_glue_init_ptrs_e(void); int small_writes_init_ptrs_e(GuestRange *, int);
void sub_001AEB80(void); void small_glue_link_free_a(void); int small_writes_link_free_a(GuestRange *, int);
void sub_001AF490(void); void small_glue_link_free_b(void); int small_writes_link_free_b(GuestRange *, int);
void sub_001AF4B0(void); void small_glue_link_free_c(void); int small_writes_link_free_c(GuestRange *, int);
void sub_001AF4D0(void); void small_glue_link_free_d(void); int small_writes_link_free_d(GuestRange *, int);
void sub_001AF6E0(void); void small_glue_link_free_e(void); int small_writes_link_free_e(GuestRange *, int);
void sub_001AF740(void); void small_glue_link_free_f(void); int small_writes_link_free_f(GuestRange *, int);
void sub_001AE3F0(void); void small_glue_set_boot_a(void);
void sub_001AE400(void); void small_glue_set_boot_b(void);
void sub_001AE410(void); void small_glue_set_boot_c(void);
void sub_001AE420(void); void small_glue_set_boot_d(void);
void sub_001AEF30(void); void small_glue_set_boot_e(void);
void sub_001AEF40(void); void small_glue_set_boot_f(void);
int small_writes_set_boot_a(GuestRange *, int); int small_writes_set_boot_b(GuestRange *, int);
int small_writes_set_boot_c(GuestRange *, int); int small_writes_set_boot_d(GuestRange *, int);
int small_writes_set_boot_e(GuestRange *, int); int small_writes_set_boot_f(GuestRange *, int);
void sub_00166490(void); void sub_001707A0(void); void sub_001853A0(void); void sub_0018F7C0(void);
void sub_001A5AF0(void); void sub_001A9D70(void); void sub_001A9E80(void);
void small_glue_get_static_a(void); void small_glue_get_static_b(void); void small_glue_get_static_c(void);
void small_glue_get_static_d(void); void small_glue_get_static_e(void); void small_glue_get_static_f(void);
void small_glue_get_static_g(void);
void sub_001AE390(void); void sub_001AE3C0(void); void sub_001AE5D0(void);
void small_glue_init_cubic_a(void); void small_glue_init_cubic_b(void); void small_glue_init_cubic_c(void);
int small_writes_init_cubic_a(GuestRange *, int); int small_writes_init_cubic_b(GuestRange *, int);
int small_writes_init_cubic_c(GuestRange *, int);
void sub_001AEFC0(void); void small_glue_init_free_records(void); int small_writes_init_free_records(GuestRange *, int);
void sub_00089C70(void); void small_glue_set_state_three(void); int small_writes_set_state_three(GuestRange *, int);
void sub_000E0A30(void); void small_glue_clear_far_flag(void); int small_writes_clear_far_flag(GuestRange *, int);
void sub_00042620(void); void small_glue_set_target_word(void); int small_writes_set_target_word(GuestRange *, int);
void sub_0012B600(void); void small_glue_get_status_byte(void);
void sub_001AA930(void); void small_glue_init_descriptor_block(void); int small_writes_init_descriptor_block(GuestRange *, int);
void sub_0002DDE0(void); void small_glue_flags_any_nine(void);
void sub_000816A0(void); void small_glue_tail_next_noop(void); int small_writes_tail_next_noop(GuestRange *, int);
void sub_00081940(void); void small_glue_nothing_holds_back(void);
void sub_00059C40(void); void arrays_glue_erase_range_76(void); int arrays_writes_erase_range_76(GuestRange *, int);
void sub_0005A240(void); void arrays_glue_vector76_destroy(void); int arrays_writes_vector76_destroy(GuestRange *, int);
void sub_0005CA70(void); void arrays_glue_erase_range_28(void); int arrays_writes_erase_range_28(GuestRange *, int);
void sub_0005C7A0(void); void arrays_glue_object_vector_destroy(void);
void sub_0005C620(void); void arrays_glue_timed_objects_step(void);
void sub_0005D390(void); void arrays_glue_vector28_kept_destroy(void); int arrays_writes_vector28_kept_destroy(GuestRange *, int);
void sub_00059B40(void); void arrays_glue_insert_range_76(void); int arrays_writes_insert_range_76(GuestRange *, int);
void sub_0010E370(void); void arrays_glue_find_sorted(void); int arrays_writes_find_sorted(GuestRange *, int);
void sub_0010E520(void); void arrays_glue_grow_arena(void); int arrays_writes_grow_arena(GuestRange *, int);
void sub_000CE570(void); void objects_glue_construct_record_table(void); int objects_writes_construct_record_table(GuestRange *, int);
void sub_00134650(void); void objects_glue_construct_system_object(void); int objects_writes_construct_system_object(GuestRange *, int);
void sub_000DB2D0(void); void objects_glue_construct_manager(void); int objects_writes_construct_manager(GuestRange *, int);
void sub_00097950(void); void objects_glue_construct_tuning_block(void); int objects_writes_construct_tuning_block(GuestRange *, int);
void sub_000D1E30(void); void objects_glue_construct_controller(void); int objects_writes_construct_controller(GuestRange *, int);
void sub_00089A70(void); void memstr_glue_debug_format_wide(void); int memstr_writes_debug_format_wide(GuestRange *, int);
void sub_00097F40(void); void objects_glue_handle_object_construct(void); int objects_writes_handle_object_construct(GuestRange *, int);
void sub_00099040(void); void objects_glue_construct_22f328(void); int objects_writes_construct_22f328(GuestRange *, int);
void sub_000A4F60(void); void objects_glue_ability_class_4_construct(void); int objects_writes_ability_class_4_construct(GuestRange *, int);
void sub_000A2C90(void); void objects_glue_ability_class_3_construct(void); int objects_writes_ability_class_3_construct(GuestRange *, int);
void sub_000A2570(void); void objects_glue_ability_class_2_construct(void); int objects_writes_ability_class_2_construct(GuestRange *, int);
void sub_0009D000(void); void objects_glue_ability_class_1_construct(void); int objects_writes_ability_class_1_construct(GuestRange *, int);
void sub_000DA910(void); void objects_glue_object_signal_event(void); int objects_writes_object_signal_event(GuestRange *, int);
void sub_000677B0(void); void objects_glue_construct_physics_descriptor(void); int objects_writes_construct_physics_descriptor(GuestRange *, int);
void sub_0007B900(void); void geometry_glue_matrix_gather_rows(void); int geometry_writes_matrix_gather_rows(GuestRange *, int);
void sub_00135A50(void); void small_glue_set_target_f50(void);
void sub_00135A60(void); void small_glue_set_target_f4c(void);
int small_writes_target_f50(GuestRange *, int); int small_writes_target_f4c(GuestRange *, int);
void sub_001AE6E0(void); void small_glue_clear_boot_block(void); int small_writes_clear_boot_block(GuestRange *, int);
void sub_001AE5B0(void); void small_glue_init_cos_84(void); int small_writes_init_cos_84(GuestRange *, int);
void sub_001AE630(void); void small_glue_init_table(void); int small_writes_init_table(GuestRange *, int);
void sub_000DDCE0(void); void small_glue_bitmap_clear_fwd(void); int small_writes_bitmap_clear_fwd(GuestRange *, int);
void sub_0019F2B0(void); void small_glue_bitmap_clear_span(void); int small_writes_bitmap_clear_span(GuestRange *, int);
void sub_000BB5E0(void); void small_glue_set_class_231630(void);
void sub_000BB690(void); void small_glue_get_field_38(void);
void sub_000D3230(void); void small_glue_get_static_24bae8(void);
void sub_000D3240(void); void small_glue_get_size_48b0(void);
void sub_000D9BF0(void); void small_glue_get_global_250b10(void);
void sub_000E4D40(void); void small_glue_identity_self(void);
void sub_000F81C0(void); void small_glue_stamp_285d18(void);
void sub_000FBC90(void); void small_glue_set_global_285da4(void);
void sub_000FBCA0(void); void small_glue_clear_global_285da4(void);
void sub_00181460(void); void small_glue_set_class_23d78c(void);
void sub_001A4250(void); void small_glue_set_class_240120(void);
int small_writes_class_word(GuestRange *, int); int small_writes_global_285d18(GuestRange *, int);
int small_writes_global_285da4(GuestRange *, int);
void sub_00082570(void); void small_glue_set_field_60(void);
void sub_00082580(void); void small_glue_set_field_64(void);
void sub_00082590(void); void small_glue_set_field_68(void);
void sub_000BBD10(void); void small_glue_stamp_class_pair(void);
void sub_000DB940(void); void small_glue_set_ref_flag_db940(void);
void sub_00122C50(void); void small_glue_set_global_f_2591a8(void);
void sub_001AA1D0(void); void small_glue_construct_1aa1d0(void);
void sub_001A4210(void); void small_glue_construct_1a4210(void);
int small_writes_field_60(GuestRange *, int); int small_writes_field_64(GuestRange *, int); int small_writes_field_68(GuestRange *, int); int small_writes_self_0_8(GuestRange *, int);
int small_writes_ref_flag_db940(GuestRange *, int); int small_writes_global_f_2591a8(GuestRange *, int);
int small_writes_construct_1aa1d0(GuestRange *, int); int small_writes_construct_1a4210(GuestRange *, int);
void sub_000D3290(void); void small_glue_fill_stride_slots(void); int small_writes_fill_stride_slots(GuestRange *, int);
void sub_0010DC80(void); void small_glue_vertex_total(void);
void sub_00089A20(void); void objects_glue_construct_record_object(void); int objects_writes_construct_record_object(GuestRange *, int);
void sub_000D36C0(void); void objects_glue_construct_pending_array(void); int objects_writes_construct_pending_array(GuestRange *, int);
void sub_000E9DD0(void); void objects_glue_construct_range_object(void); int objects_writes_construct_range_object(GuestRange *, int);
void sub_000AF5B0(void); void objects_glue_construct_ptr_array_af5b0(void); int objects_writes_construct_ptr_array_af5b0(GuestRange *, int);
void sub_000AA4F0(void); void objects_glue_object_rotation(void);
void sub_000A9AA0(void); void objects_glue_watched_handles_drop(void);
void sub_000AF9C0(void); void objects_glue_reused_object_start(void);
void sub_000AF7B0(void); void objects_glue_level_effects_take_down(void);
void sub_000AFA60(void); void objects_glue_level_effects_construct(void);
void sub_000CE8A0(void); void containers_glue_lookup_flag(void); int containers_writes_lookup_flag(GuestRange *, int);
void sub_000E36C0(void); void arrays_glue_map_insert_via_slots(void); int arrays_writes_map_insert_via_slots(GuestRange *, int);
void sub_0008A8E0(void); void arrays_glue_find_record_slot(void); int arrays_writes_find_record_slot(GuestRange *, int);
void sub_0008B1E0(void); void arrays_glue_record72_add(void); int arrays_writes_record72_add(GuestRange *, int);
void sub_0008A970(void); void arrays_glue_insert_record_gap(void); int arrays_writes_insert_record_gap(GuestRange *, int);
void sub_000363B0(void); void arrays_glue_erase_record_gap(void); int arrays_writes_erase_record_gap(GuestRange *, int);
void sub_000675D0(void); void arrays_glue_insert_record_gap64(void); int arrays_writes_insert_record_gap64(GuestRange *, int);
void sub_000680E0(void); void arrays_glue_rebuild_spawn_vector(void); int arrays_writes_rebuild_spawn_vector(GuestRange *, int);
void sub_000EC3E0(void); void small_glue_quantize_pair(void); int small_writes_quantize_pair(GuestRange *, int);
void sub_00050F30(void); void objects_glue_reset_state(void); int objects_writes_reset_state(GuestRange *, int);
void sub_001AA960(void); void geometry_glue_unit_orthogonal_check(void); int geometry_writes_unit_orthogonal_check(GuestRange *, int);
void sub_0007B9F0(void); void objects_glue_scatter_copy(void); int objects_writes_scatter_copy(GuestRange *, int);
void sub_000FACE0(void);
void sub_00110B20(void); void containers_glue_hooked_tree_erase(void); int containers_writes_hooked_tree_erase(GuestRange *, int);
void sub_00110CF0(void); void containers_glue_hooked_tree_erase_range(void);
void sub_0011A060(void); void containers_glue_destroy_236910(void);
void sub_001198D0(void); void containers_glue_listener_give_body(void);
void sub_000DDF10(void); void containers_glue_erase_six_lists(void); int containers_writes_erase_six_lists(GuestRange *, int);
void sub_0005BEB0(void);
void sub_000B8B30(void);
void sub_000C7F70(void);
void sub_0004A330(void);
void sub_00047260(void);
void sub_000E2300(void);
void sub_0006D510(void);
void sub_000B8690(void);
void sub_000C0BF0(void);
void sub_000C0DB0(void);
void sub_000D5710(void);
void sub_000D5EC0(void); void vecmath_glue_quat_rebuild(void);
void sub_00104820(void); void vecmath_glue_directed_object_point(void); int vecmath_writes_directed_object_point(GuestRange *, int);
void sub_00040890(void);
void sub_000E62E0(void);
void sub_000E6310(void);
void sub_000EA010(void);
void sub_000E9ED0(void);
void sub_000E7000(void);
void sub_000C7FF0(void);
void sub_00012070(void);
void sub_000120F0(void);
void sub_0012C4D0(void);
void sub_00066820(void);
void sub_00066830(void);
void sub_0009F2F0(void);
void sub_0008C1B0(void);
void sub_00017510(void);
void sub_000C2270(void);
void sub_000C2370(void);
void sub_00011F20(void);
void sub_0012AA40(void);
void sub_0012AA50(void); void small_glue_body_layer_name(void); int small_writes_none(GuestRange *, int);
void sub_000DB270(void);
void sub_00164CE0(void);
void sub_00164CF0(void);
void sub_00164CC0(void);
void sub_000E17E0(void);
void sub_000E8270(void);
void sub_0005EA80(void);
void sub_000F34D0(void);
void sub_0012ACD0(void);
void sub_0012D350(void);
void sub_00111650(void);
void sub_000C7CA0(void);
void sub_0011CAC0(void);
void sub_000DA870(void);
void sub_000CB240(void);
void sub_00136150(void);
void sub_00017440(void);
void sub_000DC740(void);
void sub_000DB8C0(void);
void sub_000DAB80(void); void small_glue_owned_at_18_delete(void);
void sub_000DB150(void); void small_glue_title_first_loaded(void);
void sub_000DCD40(void); void small_glue_loader_file_opened(void); int small_writes_loader_file_opened(GuestRange *, int);
void sub_000DDC70(void); void small_glue_block_request_take_back(void);
void sub_00135EA0(void);
void sub_00136080(void); void small_glue_ray_may_hit_part(void); int small_writes_arg0_byte(GuestRange *, int);
void sub_000C0A60(void);
void sub_000F9270(void);
void sub_000F9020(void); void containers_glue_pair_set_drain(void); int small_writes_decline(GuestRange *, int);
void sub_000F9FF0(void); void containers_glue_pair_set_destroy(void); int containers_writes_pair_set_destroy(GuestRange *, int);
void sub_000FEE80(void); void containers_glue_pair_subject_tell(void);
void sub_000B7870(void);
void sub_000B76A0(void); void matrix_glue_closest_points_of_lines(void); int matrix_writes_closest_points_of_lines(GuestRange *, int);
void sub_000B79A0(void);
void sub_000CCFF0(void);
void sub_00163E20(void);
void sub_00013DB0(void);
void sub_000C0DA0(void);
void sub_0004F510(void);
void sub_000A9DE0(void);
void sub_00011FE0(void);
void sub_00017500(void);
void sub_00013D80(void);
void sub_00013D90(void);
void sub_00011FF0(void);
void sub_000D4D50(void); void vecmath_glue_points_within_tolerance(void);
void sub_000D4CF0(void); void vecmath_glue_vec2_within_tolerance(void);
void sub_000C8490(void); void vecmath_glue_box_mass_properties(void); int vecmath_writes_box_mass_properties(GuestRange *, int);
void sub_000F8950(void); void small_glue_scaled_by_285d58(void);
void sub_000F8960(void); void small_glue_scaled_by_285d5c(void);
void sub_00136220(void); void containers_glue_string_class_mask(void);
void sub_00132060(void); void containers_glue_holder_string_class_mask(void);
void sub_00133E80(void); void containers_glue_wrapped_node_attribute_4(void);
void sub_00181040(void); void small_glue_set_vtable_230c9c(void); int small_writes_set_vtable_230c9c(GuestRange *, int);
void sub_000809D0(void); void containers_glue_record_table_value(void);
void sub_00080E10(void); void containers_glue_held_record_byte_0x10(void);
void sub_00080D90(void); void containers_glue_part_values_of_thing(void);
void sub_00080C90(void); void containers_glue_part_values_80c90(void);
void sub_00080AE0(void); void containers_glue_part_values_80ae0(void);
void sub_00080BF0(void); void containers_glue_part_values_80bf0(void);
void sub_00080A40(void); void containers_glue_part_values_80a40(void); int containers_writes_part_values(GuestRange *, int);
void sub_0001E3A0(void); void small_glue_dword_pair_set(void); int small_writes_dword_pair(GuestRange *, int);
void sub_00106270(void); void small_glue_instance_mark_dirty_10(void); int small_writes_instance_mark_dirty_10(GuestRange *, int);
void sub_001046E0(void); void small_glue_handle_top_flag_set(void);
void sub_000E2800(void); void lists_glue_owner_release_links(void); int lists_writes_owner_release_links(GuestRange *, int);
void sub_000E5220(void); void lists_glue_set_release_links_of_kind(void); int lists_writes_set_release_links_of_kind(GuestRange *, int);
void sub_000E5270(void); void lists_glue_set_place_kind(void);
void sub_000B4B08(void); void lists_glue_list_record_update(void); int lists_writes_list_record_update(GuestRange *, int);
void sub_000B4863(void); void memory_glue_system_heap_join(void); int memory_writes_system_heap_join(GuestRange *, int);
void sub_0004B610(void); void lists_glue_mark_subtree_flag20(void); int lists_writes_mark_subtree_flag20(GuestRange *, int);
void sub_000D9F50(void); void classes_glue_construct_233980(void); int classes_writes_construct_233980(GuestRange *, int);
void sub_000DEC80(void); void classes_glue_named_list_object_construct(void); int classes_writes_named_list_object_construct(GuestRange *, int);
void sub_000B0B50(void); void classes_glue_construct_vec3_pair(void); int classes_writes_construct_vec3_pair(GuestRange *, int);
void sub_000AD3F0(void); void classes_glue_construct_230490(void); int classes_writes_construct_230490(GuestRange *, int);
void sub_000AB610(void); void classes_glue_construct_2303cc(void); int classes_writes_construct_2303cc(GuestRange *, int);
void sub_000AB2E0(void); void classes_glue_construct_230340(void);
void sub_0010E790(void); void arrays_glue_map_insert_if_absent(void); int arrays_writes_map_insert_if_absent(GuestRange *, int);
void sub_000D9510(void); void classes_glue_construct_named_object(void); int classes_writes_construct_named_object(GuestRange *, int);
void sub_000D7FD0(void); void classes_glue_memory_object_construct(void); int classes_writes_memory_object_construct(GuestRange *, int);
void sub_000D82B0(void); void classes_glue_clock_object_construct(void);
void sub_000DAE10(void); void classes_glue_debug_drivers_construct(void); int classes_writes_debug_drivers_construct(GuestRange *, int);
void sub_000D9A30(void); void classes_glue_construct_callstack_object(void); int classes_writes_construct_callstack_object(GuestRange *, int);
void sub_000D9630(void); void classes_glue_debug_symbol_construct(void);
void sub_000DAA90(void); void classes_glue_driver_construct(void); int classes_writes_driver_construct(GuestRange *, int);
void sub_000D7540(void); void classes_glue_error_object_construct(void); int classes_writes_error_object_construct(GuestRange *, int);
void sub_000DA9A0(void); void memstr_glue_copy_colon_or_prefixed(void); int memstr_writes_copy_colon_or_prefixed(GuestRange *, int);
void sub_000FD630(void); void lists_glue_list_44_find_2c_alias(void);
void sub_00089A10(void); void small_glue_global_265a48(void);
void sub_000B7950(void); void geometry_glue_bounds_object_init(void); int geometry_writes_bounds_object_init(GuestRange *, int);
void sub_000C3430(void); void containers_glue_pair_holder_take(void); int containers_writes_pair_holder_take(GuestRange *, int);
void sub_00136330(void); void containers_glue_packed_code(void);
void sub_001362D0(void); void containers_glue_collision_filter_code(void); int containers_writes_arg0_slot(GuestRange *, int);
void sub_0008AD60(void); void arrays_glue_keyed_entry12_lookup(void); int arrays_writes_keyed_entry12_lookup(GuestRange *, int);
void sub_00132350(void); void classes_glue_construct_237b20(void); int classes_writes_construct_237b20(GuestRange *, int);
void sub_00136C40(void); void classes_glue_construct_238180(void); int classes_writes_construct_238180(GuestRange *, int);
void sub_000B0DC0(void); void small_glue_global_27090c_clear(void); int small_writes_global_27090c(GuestRange *, int);
void sub_000D81D0(void); void globals_glue_context_release(void);
void sub_000D9870(void); void globals_glue_held_block_release(void); int globals_writes_held_block_release(GuestRange *, int);
void sub_000DBAF0(void); void globals_glue_request_buffer_release(void);
void sub_000D9950(void); void globals_glue_stretch_owner_destruct(void); int globals_writes_stretch_owner_destruct(GuestRange *, int);
void sub_001248F0(void); void small_glue_counted_total(void);
void sub_000CFE50(void); void small_glue_mode_object_set(void); int small_writes_mode_object(GuestRange *, int);
void sub_00064DF0(void); void containers_glue_list_erase_by_key(void); int containers_writes_list_erase_by_key(GuestRange *, int);
void sub_00065040(void); void memory_glue_things_give_flags(void);
void sub_00064E50(void); void memory_glue_touched_things_sweep_out(void);
void sub_000650B0(void); void memory_glue_thing_sweep_destroy(void);
void sub_00066930(void); void memory_glue_drawable_copy_init(void);
void sub_000669A0(void); void memory_glue_drawable_copy_init_b(void);
void sub_00066C90(void); void memory_glue_drawn_lists_destroy(void);
void sub_00066EB0(void); void memory_glue_drawn_lists_empty(void);
void sub_0011A390(void); void lists_glue_chain_release_all(void); int lists_writes_chain_release_all(GuestRange *, int);
void sub_0011A540(void); void lists_glue_emitter_places_take(void);
void sub_00110960(void); void lists_glue_listed_animation_start_at_mark(void);
void sub_000FC120(void); void containers_glue_ease_blend_step(void); int containers_writes_ease_blend_step(GuestRange *, int);
void sub_00092A40(void); void rng_glue_spread_list_fill(void); int rng_writes_spread_list_fill(GuestRange *, int);
void sub_000951B0(void); void containers_glue_timed_list_age(void); int containers_writes_timed_list_age(GuestRange *, int);
void sub_0003C2F0(void); void lists_glue_id_timer_list_age(void); int lists_writes_id_timer_list_age(GuestRange *, int);
void sub_0002FAF0(void); void lists_glue_value_list_remove(void); int lists_writes_value_list_remove(GuestRange *, int);
void sub_0002FDB0(void); void lists_glue_character_list_remove(void); int lists_writes_character_list_remove(GuestRange *, int);
void sub_000389A0(void); void lists_glue_value_list_insert_copies(void); int lists_writes_value_list_insert_copies(GuestRange *, int);
void sub_00039590(void); void lists_glue_list_record_vector_open_gap(void);
void sub_0003C2A0(void); void lists_glue_intrusive_run_free(void); int lists_writes_intrusive_run_free(GuestRange *, int);
void sub_0003C410(void); void lists_glue_id_timer_list_delete(void); int lists_writes_id_timer_list_delete(GuestRange *, int);
void sub_000C82D0(void); void geometry_glue_mat3_transform3_transposed(void);
void sub_000C8380(void); void geometry_glue_mat3_change_frame(void);
void sub_0006F340(void); void small_glue_stored_float_compare(void);
void sub_0018D070(void); void matrix_glue_quat_scale_to_unit_xyz(void); int matrix_writes_arg0_vec4(GuestRange *, int);
void sub_000B7370(void); void nodes_glue_construct_extent_node(void);
void sub_001A16F0(void); void containers_glue_keyed_span(void); int containers_writes_arg0_slot(GuestRange *, int);
void sub_00102510(void); void containers_glue_text_line_break(void); int containers_writes_text_line_break(GuestRange *, int);
void sub_001A1740(void); void containers_glue_wide_keyed_span(void);
void sub_001A1790(void); void containers_glue_key_list_span(void);
void sub_00103130(void); void containers_glue_text_flow(void); int containers_writes_text_flow(GuestRange *, int);
void sub_00101530(void); void containers_glue_text_label_place(void); int containers_writes_text_label_place(GuestRange *, int);
void sub_0007DDD0(void); void small_glue_body_field_78(void);
void sub_00081840(void); void small_glue_body_height(void);
void sub_00132140(void); void small_glue_global_286884_field_10(void);
void sub_0007E0D0(void); void small_glue_const_22c87c(void);
void sub_00111AA0(void); void small_glue_inner_field_bc(void);
void sub_00109D30(void); void small_glue_first_entry_float_or_one(void);
void sub_00119470(void); void matrix_glue_point_in_matrix_cube(void);
void sub_0006F690(void); void matrix_glue_area_filter_accepts(void);
void sub_00065E70(void); void matrix_glue_point_outside_volumes(void);
void sub_000B8870(void); void matrix_glue_quat_from_rotation_matrix(void); int matrix_writes_quat_from_rotation_matrix(GuestRange *, int);
void sub_00081800(void);
void sub_00081820(void);
void small_glue_body_field_18(void);
void small_glue_body_field_1c(void);
void sub_00012030(void);
void sub_0012AC10(void);
void sub_00043600(void);
void sub_00163F20(void);
void sub_00128B20(void);
void sub_00011B80(void);
void sub_0012B7E0(void);
void sub_0011A110(void);
void sub_0007F380(void);
void sub_000D78B0(void);
void sub_00132070(void);
void sub_000E1B10(void);
void sub_000DA190(void);
void sub_00128B80(void);
void sub_000DA1C0(void);
void sub_000DB1F0(void);
void sub_000E9E40(void);
void sub_0012ADC0(void);
void sub_0007D3E0(void); void small_glue_body_owner_object(void); int small_writes_none(GuestRange *, int);
void sub_0007D3D0(void); void small_glue_body_attribute_2(void);
void sub_0007D3C0(void); void small_glue_body_attribute_2_set(void);
void sub_0007D420(void); void small_glue_body_set_active(void);
void sub_0012C3E0(void); void small_glue_offset_body_position(void); int small_writes_offset_body_position(GuestRange *, int);
void sub_000112D0(void); void small_glue_actor_member_current(void); int small_writes_none(GuestRange *, int);
void sub_00135620(void); void small_glue_forward_to_held(void); int small_writes_forward_to_held(GuestRange *, int);
void sub_00121800(void); void small_glue_effect_part_place(void);
void sub_001327F0(void); void small_glue_kept_body_position(void); int small_writes_kept_body_position(GuestRange *, int);
void sub_0012BA20(void); void small_glue_character_feet(void); int small_writes_character_feet(GuestRange *, int);
void sub_0012BA80(void); void small_glue_character_put_feet(void);
void sub_00124980(void); void small_glue_body_pair_position(void); int small_writes_body_pair_position(GuestRange *, int);
void sub_001249E0(void); void small_glue_body_pair_orientation(void); int small_writes_body_pair_orientation(GuestRange *, int);
void sub_00135650(void); void small_glue_one_body_orientation(void); int small_writes_one_body_orientation(GuestRange *, int);
void sub_0012B810(void); void small_glue_proxy_zero_vector(void);
void sub_00135600(void); void small_glue_led_proxy_place(void);
void sub_00135630(void); void small_glue_led_proxy_turn(void);
void sub_000AC230(void);
void sub_000AC190(void);
void sub_0005A280(void);
void sub_000B8B00(void);
void sub_00165040(void);
void sub_00015440(void);
void sub_0010D060(void);
void sub_000120E0(void);
void sub_00017540(void);
void sub_0012ABF0(void);
void sub_00111550(void);
void sub_000E1810(void);
void sub_0011BA90(void);
void sub_00104700(void);
void sub_00135F00(void);
void sub_00135F30(void); void small_glue_side_may_touch_part(void); int small_writes_arg0_byte(GuestRange *, int);
void sub_0009D490(void);
void sub_00136380(void);
void sub_000B70E0(void);
void sub_000B6FF0(void); void matrix_glue_box_bounds_vectors(void);
void sub_000B70B0(void); void matrix_glue_box_world_bounds(void);
void sub_000B0DD0(void);
void sub_000B1140(void); void objects_glue_quad_buffer_add_centred(void); int objects_writes_quad_buffer_add_centred(GuestRange *, int);
void sub_000B1020(void);
void sub_000CE130(void);
void sub_00093310(void);
void sub_000F6ED0(void);
void sub_00121140(void);
void sub_000D69B0(void);
void sub_000B87B0(void);
void sub_000B8990(void); void matrix_glue_quat_slerp(void);
void sub_000909C0(void);
void sub_000306D0(void); void containers_glue_lua_references_drop_all(void); int containers_writes_lua_references_drop_all(GuestRange *, int);
void sub_00030910(void); void containers_glue_lua_reference_set_destroy(void); int containers_writes_lua_reference_set_destroy(GuestRange *, int);
void sub_00030390(void); void containers_glue_event_tell(void);
void sub_00030400(void); void containers_glue_event_keep_function(void);
void sub_00030450(void); void containers_glue_event_tell_number(void);
void sub_000304D0(void); void containers_glue_event_tell_string(void);
void sub_00031330(void); void containers_glue_traffic_functions_register(void);
void sub_00049B60(void); void containers_glue_building_functions_register(void);
void sub_00052940(void); void containers_glue_player_functions_register(void);
void sub_000662B0(void); void containers_glue_object_pair_table_destroy(void);
void sub_00081280(void); void containers_glue_thing_note(void);
void sub_0007E810(void); void containers_glue_sorted_numbers_place(void); int containers_writes_sorted_numbers_place(GuestRange *, int);
void sub_00065540(void); void containers_glue_sweep_offer_ring(void);
void sub_00065470(void); void containers_glue_sweep_offer_array(void);
void sub_00064840(void); void containers_glue_named_thing_set_flags(void);
void sub_00063AF0(void); void containers_glue_slot_table_value_of(void);
void sub_00069EA0(void); void containers_glue_script_functions_forget(void);
void sub_000FD110(void); void containers_glue_keyed_table_construct(void); int containers_writes_keyed_table_construct(GuestRange *, int);
void sub_000FC870(void); void containers_glue_keyed_table_destroy(void); int containers_writes_keyed_table_destroy(GuestRange *, int);
void sub_000FD190(void); void containers_glue_keyed_table_free_values(void); int containers_writes_keyed_table_free_values(GuestRange *, int);
void sub_000FC8B0(void); void containers_glue_keyed_table_free_named_values(void); int containers_writes_keyed_table_free_named_values(GuestRange *, int);
void sub_0006A0D0(void); void containers_glue_script_functions_destroy(void);
void sub_00116030(void); void containers_glue_record_tables_close(void);
void sub_00112C40(void); void containers_glue_cin_library_destroy(void);
void sub_0011B900(void); void containers_glue_effect_group_destroy(void);
void sub_00052ED0(void);
void sub_00080740(void);
void sub_00139490(void);
void sub_001394B0(void);
void sub_00070D50(void); void objects_glue_lua_switch_argument(void);
void sub_0007A810(void); void objects_glue_acting_part_end(void);
void sub_0007B0C0(void); void objects_glue_acting_part_construct(void);
void sub_00073F10(void); void objects_glue_player_start_construct(void);
void sub_00074130(void); void objects_glue_state_handler_and_script(void);
void sub_00073FB0(void); void objects_glue_script_table_string(void);
void sub_000814E0(void); void objects_glue_script_string_or(void);
void sub_000814B0(void); void objects_glue_script_integer_or(void); int objects_writes_script_integer_or(GuestRange *, int);
void sub_00089020(void); void objects_glue_powerup_set_script_function(void);
void sub_00082620(void); void objects_glue_player_tell_script_bar(void);
void sub_000825A0(void); void objects_glue_player_tell_script_hit(void);
void sub_00081010(void); void objects_glue_script_player_class(void);
void sub_00073990(void); void objects_glue_script_last_type_thought(void);
void sub_00072530(void); void objects_glue_script_call_tag_effect(void);
void sub_000713D0(void); void objects_glue_script_is_id_in_group(void);
void sub_00071050(void); void objects_glue_script_region_position(void);
void sub_0008BDB0(void); void objects_glue_script_save_slots_used(void);
void sub_0008BCF0(void); void objects_glue_script_save_slot_state(void);
void sub_0008BDF0(void); void objects_glue_script_saved_text_find(void);
void sub_0008BA90(void); void objects_glue_script_saved_number_find(void);
void sub_0008B9A0(void); void objects_glue_script_saved_key_find(void);
void sub_0008BBE0(void); void objects_glue_script_saved_text_remove(void);
void sub_0008B980(void); void objects_glue_script_saved_key_remove(void);
void sub_0008BE90(void); void objects_glue_script_saved_text_add(void);
void sub_0008B9E0(void); void objects_glue_script_saved_number_add(void);
void sub_0008B900(void); void objects_glue_script_saved_key_add(void);
void sub_0008BF30(void); void objects_glue_script_add_progress(void);
void sub_00073A00(void); void objects_glue_script_add_mission(void);
void sub_00089430(void); void objects_glue_script_add_powerup(void);
void sub_00086BA0(void); void objects_glue_script_add_player_ship(void);
void sub_00084BB0(void); void objects_glue_script_add_player(void);
void sub_000810E0(void); void objects_glue_script_add_player_class(void);
void sub_00080490(void); void objects_glue_script_add_player_character(void);
void sub_0007B600(void); void objects_glue_script_add_probe_manager(void);
void sub_00139450(void);
void sub_00139410(void);
void sub_00139270(void);
void sub_00114540(void); void objects_glue_lua_reference_pair_release(void); int objects_writes_lua_reference_pair_release(GuestRange *, int);
void sub_0011C0F0(void); void objects_glue_lua_reference_holder_delete(void);
void sub_00114570(void); void objects_glue_weapon_event_tell(void);
void sub_00114630(void); void objects_glue_lua_weapon_set_event_func(void);
void sub_0011C130(void); void objects_glue_script_task_set_function(void);
void sub_0011C180(void); void objects_glue_script_task_message(void);
void sub_0011C2A0(void); void objects_glue_script_task_find(void);
void sub_0011C320(void); void objects_glue_script_timer_start(void);
void sub_00114330(void); void objects_glue_mode_keeper_forget_asked(void);
void sub_00113FF0(void); void objects_glue_music_mode_set(void);
void sub_00114160(void); void objects_glue_music_override(void);
void sub_00013F60(void);
void sub_000D41B0(void);
void sub_000FA050(void); void vecmath_glue_positive_angle_remainder(void); int vecmath_writes_positive_angle_remainder(GuestRange *, int);
void sub_000D4200(void); void vecmath_glue_pow(void);
void sub_00168600(void); void vecmath_glue_lanes_above_threshold(void); int vecmath_writes_arg2_word(GuestRange *, int);
void sub_00168640(void); void vecmath_glue_vec4_inverse_sqrt_lanes(void);
void sub_000D4960(void); void vecmath_glue_vec4_multiply_lanes(void);
void sub_00050EA0(void); void vecmath_glue_heading_set(void); int vecmath_writes_heading_set(GuestRange *, int);
void sub_00050800(void); void vecmath_glue_heading_store(void); int vecmath_writes_heading_store(GuestRange *, int);
void sub_000D5A00(void);
void sub_0009E310(void);
void sub_00104E90(void); void lists_glue_world_doom_object(void);
void sub_0002FB70(void);
void sub_000836E0(void);
void sub_00111BD0(void);
void sub_00110AC0(void); void containers_glue_owning_node_list_erase(void);
void sub_00112B90(void); void containers_glue_owning_intrusive_list_erase(void);
void sub_00110C70(void); void containers_glue_owning_short_array_erase(void);
void sub_0011B640(void); void containers_glue_owning_array_erase(void);
void sub_00111230(void); void containers_glue_owning_holder_construct(void);
void sub_001112C0(void); void containers_glue_owning_holder_destroy(void);
void sub_00011C50(void);
void sub_0001A1F0(void); void containers_glue_owned_objects_erase(void);
void sub_0001A320(void); void containers_glue_character_owned_objects_clear(void);
void sub_000357C0(void); void containers_glue_record40_vector_erase(void); int containers_writes_record40_vector_erase(GuestRange *, int);
void sub_000D8120(void);
void sub_000D8220(void); void objects_glue_game_memory_make(void);
void sub_000D8160(void);
void sub_00089840(void);
void sub_00132020(void);
void sub_00132050(void);
void sub_000D8330(void);
void sub_000FBC30(void); void timing_glue_part_wait_over(void); int timing_writes_part_wait_over(GuestRange *, int);
void sub_000FBC00(void); void timing_glue_part_wait(void);
void sub_000D8300(void); void timing_glue_game_clock_read(void);
void sub_000DA760(void);
void sub_0006B710(void);
void sub_0006C820(void); void memory_glue_holder_ring_free_blocks(void); int memory_writes_holder_ring_free_blocks(GuestRange *, int);
void sub_0006C800(void); void memory_glue_holder_ring_clear(void); int memory_writes_holder_ring_clear(GuestRange *, int);
void sub_00101950(void); void memory_glue_global_object_ring_empty(void);
void sub_001053E0(void); void memory_glue_pooled_object_ring_empty(void);
void sub_00064210(void); void memory_glue_holder_ring_delete_objects(void);
void sub_0006C890(void); void memory_glue_holder_ring_delete_missions(void);
void sub_000D8660(void);
void sub_000D87A0(void);
void sub_000D8700(void); void containers_glue_slot_pool_grow(void); int containers_writes_slot_pool_grow(GuestRange *, int);
void sub_000D86A0(void); void containers_glue_pool_blocks_free(void); int containers_writes_pool_blocks_free(GuestRange *, int);
void sub_000D8920(void); void containers_glue_slot_pool_destroy(void);
void sub_00104880(void); void containers_glue_game_slot_pool_make(void);
void sub_00104980(void); void containers_glue_game_slot_pool_delete(void);
void sub_000D88A0(void); void containers_glue_slot_pool_construct(void); int containers_writes_decline_slot_pool_life(GuestRange *, int);
void sub_00167810(void); void matrix_glue_line_pair_closest(void); int matrix_writes_line_pair_closest(GuestRange *, int);
void sub_00093C10(void); void lists_glue_tracked_object_init(void); int lists_writes_tracked_object_init(GuestRange *, int);
void sub_00093B30(void); void lists_glue_tracked_objects_draw(void);
void sub_000B9840(void); void hash_glue_probe_table_remove_shifted(void); int hash_writes_probe_table_remove_shifted(GuestRange *, int);
void sub_000B9900(void); void hash_glue_probe_table_erase_key(void); int hash_writes_probe_table_erase_key(GuestRange *, int);
void sub_001A9A60(void); void hash_glue_probe_table_remove_masked(void); int hash_writes_probe_table_remove_masked(GuestRange *, int);
void sub_001A9B30(void); void string_table_glue_remove(void); int string_table_writes_remove(GuestRange *, int);
void sub_000740B0(void); void small_glue_four_word_message_init(void); int small_writes_four_word_message(GuestRange *, int);
void sub_000E2910(void); void objects_glue_tree_find_by_key(void);
void sub_000E50F0(void); void objects_glue_tree_find_or_root(void);
void sub_0003BF90(void); void objects_glue_construct_counted_object(void); int objects_writes_construct_counted_object(GuestRange *, int);
void sub_0008AF50(void); void containers_glue_sorted_pair_table_erase(void); int containers_writes_sorted_pair_table_erase(GuestRange *, int);
void sub_001A5E50(void); void small_glue_const_8(void);
void sub_00184940(void); void small_glue_const_9(void);
void sub_00185910(void); void small_glue_const_10(void);
void sub_00184460(void); void small_glue_const_12(void);
void sub_00163630(void); void small_glue_const_17(void);
void sub_000C00C0(void); void small_glue_const_address_270b14(void);
void sub_0017BC20(void); void small_glue_global_2871f8(void);
void sub_00164CB0(void); void small_glue_dword_10(void);
void sub_001AA330(void); void small_glue_addr_90(void);
void sub_00011F30(void); void small_glue_child_10_plus_38(void);
void sub_00043440(void); void small_glue_flags_235c84_10101(void);
void sub_0007F3D0(void); void small_glue_flags_235c80_10040b00(void);
void sub_00087F70(void); void small_glue_flags_235c80_20040100(void);
void sub_0006B810(void); void small_glue_owner_field_bf8(void);
void sub_000A12C0(void); void small_glue_owner_first_dword(void);
void sub_000E9080(void); void small_glue_use_counted_bump(void); int small_writes_use_counted_bump(GuestRange *, int);
void sub_0012B5F0(void); void small_glue_set_byte_b1(void); int small_writes_set_byte_b1(GuestRange *, int);
void sub_0001AF50(void); void small_glue_flags_any_1(void);
void sub_000214A0(void); void small_glue_flags_any_f(void);
void sub_001A18E0(void); void small_glue_clear_words_1c(void); int small_writes_clear_words_1c(GuestRange *, int);
void sub_001AA300(void); void small_glue_four_dword_init(void); int small_writes_four_dword_init(GuestRange *, int);
void sub_0012AED0(void); void small_glue_child_value_08_set(void);
void sub_001A5E80(void); void small_glue_source_words_copy(void); int small_writes_source_words_copy(GuestRange *, int);
void sub_00070670(void); void small_glue_clock_copy_on_message(void); int small_writes_clock_copy_on_message(GuestRange *, int);
void sub_001360B0(void); void small_glue_objects_interact_24_1c(void);
void sub_0009C120(void); void small_glue_switchable_set_enabled(void); int small_writes_switchable_set_enabled(GuestRange *, int);
void sub_000C3990(void); void small_glue_sample_record_fold(void); int small_writes_sample_record_fold(GuestRange *, int);
void sub_000E4E50(void); void small_glue_scaled_forward_axis(void); int small_writes_scaled_forward_axis(GuestRange *, int);
void sub_0012B470(void); void small_glue_anchor_cache_get(void); int small_writes_anchor_cache_get(GuestRange *, int);
void sub_0012BB30(void); void small_glue_anchor_cache_set(void); int small_writes_anchor_cache_set(GuestRange *, int);
void sub_00123B90(void); void small_glue_offset_placer_update(void); int small_writes_offset_placer_update(GuestRange *, int);
void sub_0012FEC0(void); void small_glue_any_object_flagged(void);
void sub_00124FA0(void); void small_glue_tracked_point(void); int small_writes_tracked_point(GuestRange *, int);
void sub_000DB750(void); void small_glue_slot_record_address(void); int small_writes_slot_record(GuestRange *, int);
void sub_000DB7F0(void); void small_glue_slot_record_fill(void); int small_writes_slot_record_fill(GuestRange *, int);
void sub_000D2DB0(void); void small_glue_stepped_meter_advance(void); int small_writes_stepped_meter_advance(GuestRange *, int);
void sub_00163A20(void); void small_glue_sphere_set_bounds(void); int small_writes_sphere_set_bounds(GuestRange *, int);
void sub_0007E2A0(void); void small_glue_set_field_338(void); int small_writes_set_field_338(GuestRange *, int);
void sub_000CDB80(void); void vecmath_glue_point_track_sample(void); int vecmath_writes_point_track_sample(GuestRange *, int);
void sub_000CD440(void); void vecmath_glue_vec3_track_speed(void); int vecmath_writes_vec3_track_speed(GuestRange *, int);
void sub_0010F100(void); void vecmath_glue_look_tracks_sample(void); int vecmath_writes_look_tracks_sample(GuestRange *, int);
void sub_0010F240(void); void vecmath_glue_look_tracks_reset(void); int vecmath_writes_look_tracks_reset(GuestRange *, int);
void sub_0010F6D0(void); void vecmath_glue_look_tracks_step(void); int vecmath_writes_look_tracks_step(GuestRange *, int);
void sub_0010F880(void); void vecmath_glue_look_sets_sample(void); int vecmath_writes_look_sets_sample(GuestRange *, int);
void sub_001147E0(void); void vecmath_glue_track_player_advance(void); int vecmath_writes_track_player_advance(GuestRange *, int);
void sub_00114770(void); void vecmath_glue_track_player_start(void); int vecmath_writes_track_player_start(GuestRange *, int);
void sub_0010C6D0(void); void vecmath_glue_track_player_list_start(void); int vecmath_writes_track_player_list_start(GuestRange *, int);
void sub_0017BD70(void); void vecmath_glue_sincos_table_fill(void); int vecmath_writes_sincos_table_fill(GuestRange *, int);
void sub_00092B20(void); void vecmath_glue_orient_ring3_update(void); int vecmath_writes_orient_ring3_update(GuestRange *, int);
void sub_00034140(void); void geometry_glue_orient_tween_update(void); int geometry_writes_orient_tween_update(GuestRange *, int);
void sub_0003B270(void); void geometry_glue_swing_parts_update(void); int geometry_writes_swing_parts_update(GuestRange *, int);
void sub_0003B5D0(void); void geometry_glue_swinger_step(void);
void sub_0003AD20(void); void geometry_glue_swinger_construct(void);
void sub_0003BD00(void); void geometry_glue_swinger_note_bones(void);
void sub_00034660(void); void geometry_glue_turning_object_update(void); int geometry_writes_turning_object_update(GuestRange *, int);
void sub_0008DC30(void); void geometry_glue_vector2_rotate(void); int geometry_writes_vector2_rotate(GuestRange *, int);
void sub_0011DFD0(void); void small_glue_zero_fill_30(void); int small_writes_zero_fill_30(GuestRange *, int);
void sub_000B83C0(void); void small_glue_clear_return_self(void); int small_writes_clear_return_self(GuestRange *, int);
void sub_00163C70(void); void small_glue_headed_array_construct(void); int small_writes_headed_array_construct(GuestRange *, int);
void sub_000CFCD0(void); void small_glue_claim_object(void); int small_writes_claim_object(GuestRange *, int);
void sub_00093BF0(void); void containers_glue_node_list_erase_self(void); int containers_writes_node_list_erase_self(GuestRange *, int);
void sub_000CF0B0(void); void anim_glue_curve_sample_next(void); int anim_writes_curve_sample_next(GuestRange *, int);
void sub_000CF0F0(void); void anim_glue_blend_curve_make(void); int anim_writes_blend_curve_make(GuestRange *, int);
void sub_0009BF40(void); void objects_glue_forward_flag(void); int objects_writes_forward_flag(GuestRange *, int);
void sub_000D1C80(void); void objects_glue_flag_objects(void); int objects_writes_flag_objects(GuestRange *, int);
void sub_000D1C10(void); void objects_glue_pools_mark_kinds(void); int objects_writes_pools_mark_kinds(GuestRange *, int);
void sub_0011D650(void); void lists_glue_pool_take_clear(void); int lists_writes_pool_take_clear(GuestRange *, int);
void sub_00110820(void); void lists_glue_ordered_tree_remove(void); int lists_writes_ordered_tree_remove(GuestRange *, int);
void sub_00113B10(void); void lists_glue_used_pool_construct(void); int lists_writes_used_pool_construct(GuestRange *, int);
void sub_00113DA0(void); void lists_glue_used_pool_take(void); int lists_writes_used_pool_take(GuestRange *, int);
void sub_00113AE0(void); void lists_glue_used_pool_subject_entry(void); int lists_writes_used_pool_subject_entry(GuestRange *, int);
void sub_001320B0(void); void leaves_glue_vec4_send_zero(void); int leaves_writes_vec4_send_zero(GuestRange *, int);
void sub_0006F620(void); void small_glue_noop_clear60(void); int small_writes_noop_clear60(GuestRange *, int);
void sub_00113EE0(void); void small_glue_reset_init_block(void); int small_writes_reset_init_block(GuestRange *, int);
void sub_000C6EB0(void); void small_glue_construct_params(void); int small_writes_construct_params(GuestRange *, int);
void sub_00048F10(void); void small_glue_construct_tuned(void); int small_writes_construct_tuned(GuestRange *, int);
void sub_001AF060(void); void small_glue_stamp_globals(void); int small_writes_stamp_globals(GuestRange *, int);
void sub_000AA6C0(void); void classes_glue_construct_sentinel(void); int classes_writes_construct_sentinel(GuestRange *, int);
void sub_00114750(void); void classes_glue_record_114750_init(void); int classes_writes_record_114750_init(GuestRange *, int);
void sub_000AA720(void); void classes_glue_construct_22af08(void);
void sub_0001D3D0(void); void classes_glue_construct_227218(void); int classes_writes_construct_227218(GuestRange *, int);
void sub_00026800(void); void classes_glue_construct_227b4c(void); int classes_writes_construct_227b4c(GuestRange *, int);
void sub_00128C80(void); void matrix_glue_quat_self_from_matrix(void); int matrix_writes_quat_self_from_matrix(GuestRange *, int);
void sub_000D6110(void); void matrix_glue_inverse_affine(void); int matrix_writes_inverse_affine(GuestRange *, int);
void sub_000945D0(void); void arrays_glue_vector_erase_shift_tail(void); int arrays_writes_vector_erase_shift_tail(GuestRange *, int);
void sub_0010F270(void); void arrays_glue_array48_erase(void); int arrays_writes_array48_erase(GuestRange *, int);
void sub_0010C340(void); void arrays_glue_array28_make_room(void); int arrays_writes_array28_make_room(GuestRange *, int);
void sub_000E47D0(void); void arrays_glue_owned_vector_erase(void);
void sub_000E4850(void); void arrays_glue_doomed_destroy(void);
void sub_000E4900(void); void arrays_glue_doomed_free_all(void);
void sub_000E32B0(void); void arrays_glue_picture_done(void);
void sub_0016B3F0(void); void matrix_glue_ray_tri_signs(void); int matrix_writes_ray_tri_signs(GuestRange *, int);
void sub_0017E540(void); void matrix_glue_butterfly32_inplace(void); int matrix_writes_butterfly32_inplace(GuestRange *, int);
void sub_000F2420(void); void matrix_glue_hierarchy_update_ring(void); int matrix_writes_hierarchy_update_ring(GuestRange *, int);
void sub_00125040(void); void objects_glue_attachment_vec3(void); int objects_writes_attachment_vec3(GuestRange *, int);
void sub_0005BC90(void); void geometry_glue_angle_tween_step(void); int geometry_writes_angle_tween_step(GuestRange *, int);
void sub_0005BF00(void); void geometry_glue_angle_spring_step(void); int geometry_writes_angle_spring_step(GuestRange *, int);
void sub_0004E280(void); void geometry_glue_stick_to_square(void); int geometry_writes_stick_to_square(GuestRange *, int);
void sub_000E2970(void); void objects_glue_linked_node_attach(void); int objects_writes_linked_node_attach(GuestRange *, int);
void sub_000F55E0(void); void matrix_glue_holder_facing_plane(void); int matrix_writes_holder_facing_plane(GuestRange *, int);
void sub_001A0090(void); void matrix_glue_facing_node_set_world(void); int matrix_writes_facing_node_set_world(GuestRange *, int);
void sub_000CFC00(void); void objects_glue_active_slot_claim(void); int objects_writes_active_slot_claim(GuestRange *, int);
void sub_000D02F0(void); void objects_glue_delayed_sound_step(void); int objects_writes_delayed_sound_step(GuestRange *, int);
void sub_000D0250(void); void objects_glue_delayed_sound_stop(void); int objects_writes_delayed_sound_stop(GuestRange *, int);
void sub_000D3AA0(void); void objects_glue_delayed_request_update(void); int objects_writes_delayed_request_update(GuestRange *, int);
void sub_000D3B00(void); void objects_glue_music_change(void); int objects_writes_music_change(GuestRange *, int);
void sub_000D2280(void); void objects_glue_slot_handover_update(void); int objects_writes_slot_handover_update(GuestRange *, int);
void sub_000D0A60(void); void objects_glue_sounds_step(void);
void sub_000D0A40(void); void objects_glue_all_sounds_stop(void); int objects_writes_all_sounds_stop(GuestRange *, int);
void sub_000D0A20(void); void objects_glue_sounds_shut_down(void);
void sub_000D0950(void); void objects_glue_pool_manager_create(void);
void sub_000D1BA0(void); void objects_glue_pools_call_sounding(void);
void sub_000F2850(void); void matrix_glue_placed_node_update_world(void); int matrix_writes_placed_node_update_world(GuestRange *, int);
void sub_000D55D0(void); void vecmath_glue_quat_from_axis_angle(void); int vecmath_writes_quat_from_axis_angle(GuestRange *, int);
void sub_000D54E0(void); void vecmath_glue_quat_between_directions(void); int vecmath_writes_quat_between_directions(GuestRange *, int);
void sub_000D7150(void); void vecmath_glue_turn_from_z_axis(void); int vecmath_writes_turn_from_z_axis(GuestRange *, int);
void sub_000D6370(void); void vecmath_glue_matrix_along_direction(void);
void sub_0010ECE0(void); void vecmath_glue_angle_turn_towards(void);
void sub_0010EE10(void); void vecmath_glue_angle_turn_between(void); int vecmath_writes_angle_turn_between(GuestRange *, int);
void sub_00107A90(void); void matrix_glue_object_composed_matrix(void); int matrix_writes_object_composed_matrix(GuestRange *, int);
void sub_001078C0(void); void animation_glue_object_record_for_key(void);
void sub_0010EF50(void); void vecmath_glue_spherical_to_vec3(void); int vecmath_writes_spherical_to_vec3(GuestRange *, int);
void sub_0010EFB0(void); void vecmath_glue_step_towards(void);
void sub_00168690(void); void vecmath_glue_vec4_replace_below(void); int vecmath_writes_vec4_replace_below(GuestRange *, int);
void sub_000D03C0(void); void objects_glue_object_pool_construct(void); int objects_writes_object_pool_construct(GuestRange *, int);
void sub_000D1910(void); void objects_glue_pool_object_give_back(void); int objects_writes_pool_object_give_back(GuestRange *, int);
void sub_000D1970(void); void objects_glue_positioned_object_start(void); int objects_writes_positioned_object_start(GuestRange *, int);
void sub_000D19D0(void); void objects_glue_pool_object_spawn(void); int objects_writes_pool_object_spawn(GuestRange *, int);
void sub_00067480(void); void arrays_glue_record64_erase(void); int arrays_writes_record64_erase(GuestRange *, int);
void sub_000DBCE0(void); void objects_glue_init_233bc4(void); int objects_writes_init_233bc4(GuestRange *, int);
void sub_000DBEA0(void); void objects_glue_delete_233bc4(void); int objects_writes_delete_233bc4(GuestRange *, int);
void sub_000E52C0(void); void geometry_glue_scale_2d_apply(void); int geometry_writes_scale_2d_apply(GuestRange *, int);
void sub_000FEFD0(void); void records_glue_record_use_register(void); int records_writes_record_use_register(GuestRange *, int);
void sub_00069480(void); void arrays_glue_vector56_open_gap(void); int arrays_writes_vector56_open_gap(GuestRange *, int);
void sub_0006DC70(void); void small_glue_vtable_22b894_set(void);
void sub_0003A3F0(void); void small_glue_vtable_clear(void);
void sub_000D9BE0(void); void small_glue_global_250b0c_get(void);
void sub_00132030(void); void small_glue_global_286884_child(void);
void sub_0010DCA0(void); void vertex_glue_vertex_sized_total(void);
void sub_0008A620(void); void arrays_glue_record72_find(void); int arrays_writes_record72_find(GuestRange *, int);
void sub_0008AE20(void); void arrays_glue_owned_record_find(void); int arrays_writes_owned_record_find(GuestRange *, int);
void sub_00049BD0(void); void arrays_glue_array_erase_value(void); int arrays_writes_array_erase_value(GuestRange *, int);
void sub_00089440(void); void arrays_glue_array4_erase_value(void); int arrays_writes_array4_erase_value(GuestRange *, int);
void sub_00091600(void); void arrays_glue_shift_records(void); int arrays_writes_shift_records(GuestRange *, int);
void sub_0005AE00(void); void arrays_glue_gap_shift_records(void); int arrays_writes_gap_shift_records(GuestRange *, int);
void sub_00037EA0(void); void arrays_glue_search_record(void); int arrays_writes_search_record(GuestRange *, int);
void sub_0008A730(void); void arrays_glue_shift_records_72(void); int arrays_writes_shift_records_72(GuestRange *, int);
void sub_0005FE50(void); void arrays_glue_find_slot(void); int arrays_writes_find_slot(GuestRange *, int);
void sub_0008A690(void); void arrays_glue_record12_erase(void); int arrays_writes_record12_erase(GuestRange *, int);
void sub_000D3D70(void); void objects_glue_slot_object_setup(void); int objects_writes_slot_object_setup(GuestRange *, int);
void sub_000D3350(void); void objects_glue_slot_play_at(void); int objects_writes_slot_play_at(GuestRange *, int);
void sub_000D3F90(void); void objects_glue_slot_hear(void); int objects_writes_slot_hear(GuestRange *, int);
void sub_000D3930(void); void objects_glue_sound_table_ensure(void);
void sub_000D3420(void); void objects_glue_pending_sound_request(void);
void sub_00037230(void); void small_glue_dword_clear_indirect(void);
void sub_0006ACF0(void); void small_glue_global_2487a8_flag_set(void); int small_writes_global_2487a8_flag(GuestRange *, int);
void sub_0006AD00(void); void small_glue_global_2487a8_flag_clear(void);
void sub_001226E0(void); void small_glue_global_2867f4_bit1_set(void); int small_writes_global_2867f4(GuestRange *, int);
void sub_001226F0(void); void small_glue_global_2867f4_bit1_clear(void);
void sub_001AA1C0(void); void small_glue_dword_copy_to_14(void); int leaves_writes_ecx_14_4(GuestRange *, int);
void sub_001A9880(void); void small_glue_count_leading_sentinels(void);
void sub_0007B9C0(void); void objects_glue_flagged_tree_notify(void); int objects_writes_flagged_tree_notify(GuestRange *, int);
void sub_0004B350(void); void objects_glue_placed_thing_play(void);
void sub_0004B4F0(void); void objects_glue_placed_thing_apply(void);
void sub_0004B660(void); void objects_glue_placed_thing_show(void);
void sub_0004C240(void); void objects_glue_object_notify_inner(void);
void sub_0004DC70(void); void objects_glue_object_as_kind_2b34a201(void);
void sub_0004ED40(void); void objects_glue_going_on_end(void);
void sub_00090070(void); void objects_glue_camera_with_part_notify(void);
void sub_00090090(void); void objects_glue_camera_with_part_stop(void); int objects_writes_decline(GuestRange *, int);
void sub_0008C0B0(void); void objects_glue_block_zero_init(void); int objects_writes_block_zero_init(GuestRange *, int);
void sub_0008C120(void); void objects_glue_saved_block_read(void); int objects_writes_saved_block_read(GuestRange *, int);
void sub_00082330(void); void small_glue_float_14_via_0c(void);
void sub_00051000(void); void small_glue_float_14_via_70(void);
void sub_000CE670(void); void small_glue_refresh_2745b4(void); int small_writes_2745b4(GuestRange *, int);
void sub_000C79D0(void); void objects_glue_forward_range_request(void); int objects_writes_forward_range_request(GuestRange *, int);
void sub_0005D8F0(void); void objects_glue_construct_vtables_22a7d4(void); int objects_writes_construct_vtables_22a7d4(GuestRange *, int);
void sub_000D9400(void); void objects_glue_register_object_d91f0(void); int objects_writes_register_object_d91f0(GuestRange *, int);
void sub_000D3250(void); void objects_glue_update_used_slots(void); int objects_writes_update_used_slots(GuestRange *, int);
void sub_00069660(void); void arrays_glue_vector56_append(void); int arrays_writes_vector56_append(GuestRange *, int);
void sub_00059E50(void); void arrays_glue_vector76_append(void); int arrays_writes_vector76_append(GuestRange *, int);
void sub_00059EB0(void); void arrays_glue_named_record_add(void); int arrays_writes_named_record_add(GuestRange *, int);
void sub_0011D560(void); void arrays_glue_sorted_dword_insert(void); int arrays_writes_sorted_dword_insert(GuestRange *, int);
void sub_0010E720(void); void arrays_glue_dword_vector_insert(void); int arrays_writes_dword_vector_insert(GuestRange *, int);
void sub_000CEEE0(void); void arrays_glue_scale_lookup(void); int arrays_writes_scale_lookup(GuestRange *, int);
void sub_001A72F0(void); void geometry_glue_vec3_minmax_accum(void); int geometry_writes_vec3_minmax(GuestRange *, int);
void sub_000D8850(void);
void sub_00111590(void);
void sub_00104EE0(void); void containers_glue_listed_slot_object_destroy(void); int containers_writes_listed_slot_object_destroy(GuestRange *, int);
void sub_00111620(void);
void sub_0005A780(void); void containers_glue_timed_table_construct(void); int containers_writes_timed_table_construct(GuestRange *, int);
void sub_0011A230(void); void containers_glue_construct_236910(void); int containers_writes_construct_236910(GuestRange *, int);
void sub_0006C500(void); void containers_glue_construct_22b658(void); int containers_writes_construct_22b658(GuestRange *, int);
void sub_000BAF50(void);
void sub_000804A0(void); void objects_glue_object_class_check_unless_flagged(void);
void sub_001083F0(void); void objects_glue_helper_terms_total(void);
void sub_00104780(void); void objects_glue_held_object_set_8c(void); int objects_writes_held_object_set_8c(GuestRange *, int);
void sub_00104760(void); void objects_glue_forward_to_held_object(void); int objects_writes_forward_to_held_object(GuestRange *, int);
void sub_00019F90(void); void objects_glue_prop_parts_step(void);
void sub_00011860(void); void objects_glue_character_animation_step(void);
void sub_00013AB0(void); void objects_glue_carrying_character_step(void);
void sub_00013B00(void); void objects_glue_owned_things_erase(void);
void sub_000428F0(void); void objects_glue_prop_looks_step(void); int objects_writes_prop_looks_step(GuestRange *, int);
void sub_0008D650(void); void objects_glue_character_group_update(void);
void sub_0008D780(void); void objects_glue_character_group_message(void);
void sub_00076130(void); void objects_glue_polled_set_message(void);
void sub_00076420(void); void objects_glue_polled_set_construct(void);
void sub_000738C0(void); void objects_glue_player_held_of_kind(void);
void sub_000739E0(void); void objects_glue_player_held_clear_0x108(void); int objects_writes_player_held_clear_0x108(GuestRange *, int);
void sub_0007E7E0(void); void objects_glue_object_by_id_of_kind(void);
void sub_0008E360(void); void objects_glue_object_is_kind_ee6c29ec(void); int objects_writes_first_argument(GuestRange *, int);
void sub_0007DDE0(void); void objects_glue_character_clip_start(void);
void sub_0007E2B0(void); void objects_glue_character_event_play(void);
void sub_0007E310(void); void objects_glue_character_event_is_playing(void);
void sub_0007E3F0(void); void objects_glue_first_kept_effect_end(void);
void sub_0007E410(void); void objects_glue_second_kept_effect_start(void);
void sub_0007E3D0(void); void objects_glue_first_kept_effect_start(void);
void sub_0007E430(void); void objects_glue_second_kept_effect_end(void);
void sub_0007E5D0(void); void objects_glue_character_set_support(void);
void sub_00080500(void); void objects_glue_character_request_c530488b(void);
void sub_000806F0(void); void objects_glue_character_request_d3af99d1(void);
void sub_000817E0(void); void objects_glue_character_state_ask(void);
void sub_00081870(void); void objects_glue_owned_body_set_velocity(void);
void sub_000898E0(void); void objects_glue_save_event_take(void);
void sub_00087D60(void); void objects_glue_second_object_take_out(void);
void sub_00087D00(void); void objects_glue_first_object_take_out(void);
void sub_00085410(void); void objects_glue_character_switch_begin(void);
void sub_00084C30(void); void objects_glue_first_character_played(void);
void sub_00084BC0(void); void objects_glue_second_character_played(void);
void sub_00081C40(void); void objects_glue_character_in_two_states(void);
void sub_00081970(void); void objects_glue_nothing_at_work(void);
void sub_000816B0(void); void objects_glue_character_start(void);
void sub_0007F430(void); void objects_glue_child_activate(void);
void sub_0007E6D0(void); void objects_glue_character_place(void);
void sub_0007E590(void); void objects_glue_mover_part_ask_0x98(void);
void sub_0007E1D0(void); void objects_glue_character_note_event(void);
void sub_0007E190(void); void objects_glue_character_hold_start(void);
void sub_0007DF20(void); void objects_glue_tracks_set_part(void); int objects_writes_tracks_set_part(GuestRange *, int);
void sub_0007B750(void); void objects_glue_object_tell_286788(void);
void sub_0007B220(void); void objects_glue_name_set_save(void);
void sub_0007B090(void); void objects_glue_class_22c5d4_is_kind(void);
void sub_0007B060(void); void objects_glue_character_within_limit(void);
void sub_0007A2B0(void); void objects_glue_method_of_10d8e0(void);
void sub_00076190(void); void objects_glue_world_drop_list(void);
void sub_00081880(void); void objects_glue_owned_body_set_orientation(void);
void sub_000861A0(void); void objects_glue_character_stop(void);
void sub_000861B0(void); void objects_glue_character_resume(void);
void sub_0007EEB0(void); void objects_glue_character_name_remove(void); int objects_writes_character_name_remove(GuestRange *, int);
void sub_0007E0E0(void); void objects_glue_character_aim_place(void);
void sub_00082660(void); void objects_glue_player_tune(void);
void sub_0008A020(void); void objects_glue_saves_step(void);
void sub_00089F00(void); void objects_glue_save_block_read(void);
void sub_00089C80(void); void objects_glue_save_slots_read(void);
void sub_00089B80(void); void objects_glue_signed_block_read(void);
void sub_0008DCD0(void); void objects_glue_ship_flight_script_call(void);
void sub_00088A90(void); void objects_glue_ship_delete(void);
void sub_0008C4C0(void); void objects_glue_ship_base_delete(void);
void sub_00085280(void); void objects_glue_player_leave_ship(void);
void sub_00088340(void); void objects_glue_ship_hang_second(void);
void sub_000882E0(void); void objects_glue_ship_hang_first(void);
void sub_00085FA0(void); void objects_glue_carried_choice_hide(void);
void sub_00080770(void); void objects_glue_player_may_act_on(void);
void sub_00080510(void); void objects_glue_player_stagger(void);
void sub_00080F00(void); void objects_glue_player_is_untouched(void);
void sub_0007F130(void); void objects_glue_effect_shown_keep(void);
void sub_0007F040(void); void objects_glue_third_kept_effect_end(void);
void sub_0007EF90(void); void objects_glue_sorted_names_add(void); int objects_writes_sorted_names_add(GuestRange *, int);
void sub_0007F070(void); void objects_glue_character_name_add(void); int objects_writes_character_name_add(GuestRange *, int);
void sub_0007DD30(void); void objects_glue_character_stop_and_wait(void);
void sub_000885C0(void); void objects_glue_spoken_line_say(void);
void sub_00089740(void); void objects_glue_saves_start(void);
void sub_000897E0(void); void objects_glue_saves_block_read(void);
void sub_00089890(void); void objects_glue_saves_slots_read(void);
void sub_00083870(void); void objects_glue_owner_of_parts_destruct(void);
void sub_0008FCF0(void); void objects_glue_model_state_message(void);
void sub_0008EB70(void); void objects_glue_first_state_message(void); int objects_writes_decline(GuestRange *, int);
void sub_00056830(void); void objects_glue_put_away_state_message(void);
void sub_00058780(void); void objects_glue_other_body_set_mode(void);
void sub_00058950(void); void objects_glue_other_body_unused_message(void);
void sub_00058F50(void); void objects_glue_side_model_put_away(void);
void sub_000585E0(void); void objects_glue_hanging_object_take_off(void);
void sub_0004A3E0(void); void objects_glue_class_2297c0_destroy(void);
void sub_0005DDE0(void); void objects_glue_contact_tell_first(void);
void sub_0005E3A0(void); void objects_glue_contact_sort_out(void);
void sub_0008D200(void); void objects_glue_creature_message(void);
void sub_0002EBB0(void); void objects_glue_frame_group_after_physics(void);
void sub_0002EBE0(void); void objects_glue_frame_group_step(void);
void sub_0002EC20(void); void objects_glue_frame_group_update(void);
void sub_000760C0(void); void objects_glue_polled_objects_poll(void);
void sub_00043C20(void); void objects_glue_view_change_note(void);
void sub_001095A0(void); void objects_glue_object_event_play(void);
void sub_00113CB0(void); void objects_glue_started_effect_goes_on(void); int objects_writes_started_effect_goes_on(GuestRange *, int);
void sub_00011F90(void); void objects_glue_character_effect_goes_on(void); int objects_writes_character_effect_goes_on(GuestRange *, int);
void sub_00113E00(void); void objects_glue_mode_name(void);
void sub_00111520(void); void objects_glue_based_value_give(void);
void sub_00101730(void); void objects_glue_ring_objects_tick(void);
void sub_00104DB0(void); void objects_glue_world_step(void);
void sub_00105170(void); void objects_glue_world_empty(void);
void sub_00105BD0(void); void objects_glue_object_follower_drop(void);
void sub_00105C40(void); void objects_glue_object_body_set_free(void);
void sub_00105FB0(void); void objects_glue_object_set_engaged(void);
void sub_00106AE0(void); void objects_glue_object_made_remove(void);
void sub_00106D40(void); void objects_glue_object_other_records_post(void);
void sub_00106DA0(void); void objects_glue_object_records_post(void);
void sub_0010D690(void); void objects_glue_body_follower_construct(void); int objects_writes_body_follower_construct(GuestRange *, int);
void sub_0010D720(void); void objects_glue_body_follower_step(void);
void sub_0010D870(void); void objects_glue_body_follower_start(void);
void sub_0010D8E0(void); void objects_glue_body_follower_stop(void);
void sub_001061D0(void); void objects_glue_object_follow_body(void);
void sub_001059B0(void); void objects_glue_object_step_sounds(void);
void sub_001066F0(void); void objects_glue_object_step(void);
void sub_00106E30(void); void objects_glue_object_reach_update(void);
void sub_00107240(void); void objects_glue_object_destroyed(void);
void sub_001048E0(void); void objects_glue_world_game_step(void);
void sub_001048C0(void); void objects_glue_game_world_delete(void);
void sub_00104960(void); void objects_glue_world_draw_picture(void);
void sub_00105B50(void); void objects_glue_character_body_clear(void);
void sub_00105BA0(void); void objects_glue_character_mover_delete(void);
void sub_00104C20(void); void objects_glue_put_off_messages_deliver(void);
void sub_00105280(void); void objects_glue_world_step_begin(void);
void sub_001053B0(void); void objects_glue_handle_list_delete(void);
void sub_00105460(void); void objects_glue_world_construct(void);
void sub_00106100(void); void objects_glue_object_mode_set(void);
void sub_0009B7E0(void); void objects_glue_weapon_looks_step(void);
void sub_0009BDB0(void); void objects_glue_weapon_effect_off(void);
void sub_0009B7C0(void); void objects_glue_weapon_model_show(void);
void sub_0009BD40(void); void objects_glue_weapon_effect_on(void);
void sub_0009BE20(void); void objects_glue_weapon_looks_aim_point(void); int objects_writes_decline(GuestRange *, int);
void sub_0009B6E0(void); void objects_glue_weapon_looks_show(void); int objects_writes_decline(GuestRange *, int);
void sub_0001E300(void); void objects_glue_body_after_physics(void);
void sub_00111A80(void); void objects_glue_probe_move(void);
void sub_001119D0(void); void objects_glue_probe_put_in_world(void);
void sub_001119F0(void); void objects_glue_probe_ask(void);
void sub_001119B0(void); void objects_glue_probe_destroy(void);
void sub_000A7790(void); void objects_glue_ray_aim(void);
void sub_00081B70(void); void objects_glue_placement_turn(void);
void sub_0011D770(void); void objects_glue_clipped_object_step(void);
void sub_00104710(void); void objects_glue_handle_change_flags(void);
void sub_00104730(void); void objects_glue_handle_set_colour(void);
void sub_000FA1B0(void); void objects_glue_named_child_of(void);
void sub_0004A320(void); void objects_glue_held_object_call(void);
void sub_00104720(void); void objects_glue_handle_move_object(void);
void sub_001047D0(void); void objects_glue_handle_call_11be20(void);
void sub_0010C0F0(void); void objects_glue_attached_items_call(void);
void sub_0003AEF0(void); void objects_glue_character_effect_follow(void);
void sub_000DB0E0(void); void objects_glue_kept_routine_call(void);
void sub_000D2E50(void); void objects_glue_as_resource_manager(void);
void sub_000D2480(void); void objects_glue_voice_forget(void);
void sub_000D2410(void); void objects_glue_sound_object_finish(void);
void sub_000D09F0(void); void objects_glue_sounds_reset(void);
void sub_000CFE20(void); void objects_glue_slot_object_finish(void);
void sub_000DB450(void); void objects_glue_manager_step(void);
void sub_000DB0F0(void); void objects_glue_level_load_begin(void);
void sub_000DB540(void); void objects_glue_startup_path_make(void); int objects_writes_startup_path_make(GuestRange *, int);
void sub_000D39F0(void); void objects_glue_sound_end_script_set(void);
void sub_000D3A40(void); void objects_glue_sound_end_script_run(void);
void sub_000DB980(void); void objects_glue_database_step_function_set(void);
void sub_000DB9F0(void); void objects_glue_database_other_function_set(void);
void sub_000DB9C0(void); void objects_glue_database_script_step(void);
void sub_000DB220(void); void objects_glue_database_find_by_name(void);
void sub_000DAA50(void); void objects_glue_lua_file_open(void);
void sub_000DAA70(void); void objects_glue_lua_file_close(void); int objects_writes_lua_file_close(GuestRange *, int);
void sub_00108260(void); void objects_glue_prop_body_make(void);
void sub_00119940(void); void objects_glue_body_keeper_make_bodies(void);
void sub_001066B0(void); void objects_glue_prop_late_step(void);
void sub_001064E0(void); void objects_glue_prop_spots_place(void); int objects_writes_prop_spots_place(GuestRange *, int);
void sub_001065C0(void); void objects_glue_prop_spots_step(void);
void sub_00106C30(void); void objects_glue_prop_spots_make(void);
void sub_00107F10(void); void objects_glue_instance_look_any(void);
void sub_0008C240(void); void objects_glue_object_do_b4_while_alive(void);
void sub_0008C1E0(void); void objects_glue_object_effect_with_controller(void);
void sub_0003A3C0(void); void objects_glue_behaviours_begin(void);
void sub_000520C0(void); void objects_glue_group_message(void);
void sub_00065E50(void); void objects_glue_simulate_65e00(void);
void sub_00065F60(void); void objects_glue_simulate_65eb0(void);
void sub_00066D70(void); void objects_glue_simulate_66be0(void);
void sub_00068FC0(void); void objects_glue_simulate_68ee0(void);
void sub_00092140(void); void objects_glue_simulate_920d0(void);
void sub_000DAA30(void); void objects_glue_owned_item_tell_owner(void);
void sub_000D9480(void); void objects_glue_message_list_tell(void);
void sub_00012A60(void); void objects_glue_character_after_physics(void); int objects_writes_decline(GuestRange *, int);
void sub_00011290(void); void objects_glue_character_renumber(void);
void sub_000113D0(void); void objects_glue_character_let_go(void);
void sub_000139B0(void); void objects_glue_character_after_physics_4(void);
void sub_00012240(void); void objects_glue_body_owner_test(void);
void sub_000121B0(void); void objects_glue_body_owner_set_in_world(void);
void sub_00012230(void); void objects_glue_body_owner_is_idle(void);
void sub_00012100(void); void objects_glue_body_owner_drive(void);
void sub_00012110(void); void objects_glue_body_owner_drive_spin(void);
void sub_00012140(void); void objects_glue_body_owner_set_spin(void);
void sub_00012150(void); void objects_glue_body_owner_spin(void);
void sub_00012160(void); void objects_glue_body_owner_push(void);
void sub_00012170(void); void objects_glue_body_owner_position(void);
void sub_00012180(void); void objects_glue_body_owner_orientation(void);
void sub_00012190(void); void objects_glue_body_owner_place(void);
void sub_000121A0(void); void objects_glue_body_owner_turn(void);
void sub_000121D0(void); void objects_glue_body_owner_pass_on_34(void);
void sub_000121E0(void); void objects_glue_body_owner_set_value_9c(void);
void sub_000121F0(void); void objects_glue_body_owner_set_value_a0(void);
void sub_00012200(void); void objects_glue_body_owner_set_motion_14(void);
void sub_00012210(void); void objects_glue_body_owner_set_motion_18(void);
void sub_00012220(void); void objects_glue_body_owner_set_free(void);
void sub_00012250(void); void objects_glue_body_owner_is_attached(void);
void sub_00012260(void); void objects_glue_body_owner_before_step(void);
void sub_00012270(void); void objects_glue_body_owner_after_step(void);
void sub_00011380(void); void objects_glue_character_steps_normally(void);
void sub_00016EA0(void); void objects_glue_character_body_is_of_four(void);
void sub_00016E80(void); void objects_glue_character_body_is_singled_out(void);
void sub_00017480(void); void objects_glue_actor_description_value(void);
void sub_0001AF80(void); void objects_glue_behaviour_actor_description(void);
void sub_0001BFE0(void); void objects_glue_timed_behaviour_step(void); int objects_writes_timed_behaviour_step(GuestRange *, int);
void sub_0001AF90(void); void objects_glue_behaviour_abilities_update(void);
void sub_0001B0E0(void); void objects_glue_behaviour_take_switches(void); int objects_writes_behaviour_take_switches(GuestRange *, int);
void sub_0001C030(void); void objects_glue_wander_parts_hear(void);
void sub_0001F330(void); void objects_glue_state_keeper_first_states(void); int objects_writes_state_keeper_first_states(GuestRange *, int);
void sub_0001F010(void); void objects_glue_state_keeper_twelve_states(void);
void sub_0003A340(void); void objects_glue_numbered_parts_event(void);
void sub_0003A3E0(void); void objects_glue_numbered_parts_choose(void);
void sub_0003A3A0(void); void objects_glue_numbered_parts_start(void);
void sub_0003A760(void); void objects_glue_task_run(void);
void sub_000817C0(void);
void sub_00082550(void);
void sub_000CE640(void);
void sub_00035020(void);
void sub_000CFCE0(void);
void sub_000D2200(void); void objects_glue_slot_take_or_release(void); int objects_writes_slot_take_or_release(GuestRange *, int);
void sub_000CFD00(void);
void sub_000D0190(void); void objects_glue_positioned_handle_set(void); int objects_writes_positioned_handle_set(GuestRange *, int);
void sub_000D01D0(void); void objects_glue_three_part_sound_start(void); int objects_writes_three_part_sound_start(GuestRange *, int);
void sub_000E27D0(void);
void sub_0011F020(void); void objects_glue_object_nodes_update(void); int objects_writes_decline(GuestRange *, int);
void sub_0011D060(void); void objects_glue_effect_parts_update(void);
void sub_0011CF30(void); void objects_glue_effect_step(void);
void sub_0011D350(void); void objects_glue_effect_make(void);
void sub_0011D0C0(void); void objects_glue_effect_parts_set_flags(void);
void sub_0011CEA0(void); void objects_glue_effect_parts_hand(void);
void sub_000CFB50(void);
void sub_0003A510(void);
void sub_000B8320(void);
void sub_000B8380(void); void objects_glue_sphere_shape_construct(void);
void sub_000B8000(void); void objects_glue_capsule_shape_construct(void); int objects_writes_capsule_shape(GuestRange *, int);
void sub_000C7E80(void);
void sub_00055CF0(void);
void sub_000D41C0(void);
void sub_000D41E0(void);
void sub_000D4210(void);
void sub_000B8770(void); void vecmath_glue_acos_or_end(void); int vecmath_writes_none(GuestRange *, int);
void sub_000D4390(void);
void sub_000FBCB0(void);
void sub_000D8110(void);
void sub_00041730(void);
void sub_0003A390(void);
void sub_00111440(void);
void sub_000D52A0(void);
void sub_0015D300(void); void memstr_glue_copy_six_vectors(void); int memstr_writes_copy_six_vectors(GuestRange *, int);
void sub_000DC680(void); void memstr_glue_label_set_once(void); int memstr_writes_label_set_once(GuestRange *, int);
void sub_00059E30(void); void memstr_glue_hashed_name64_set(void); int memstr_writes_hashed_name64_set(GuestRange *, int);
void sub_000DC0F0(void); void memstr_glue_package_path_build(void); int memstr_writes_package_path_build(GuestRange *, int);
void sub_000D4520(void);
void sub_000D4660(void);
void sub_000D4680(void);
void sub_00032770(void); void vecmath_glue_orientation_pitch(void);
void sub_000D44F0(void);
void sub_000D4E10(void);
void sub_000D4EF0(void);
void sub_000D4FD0(void);
void sub_000D5CC0(void);
void sub_000D6960(void);
void sub_000D6830(void);
void sub_000D68C0(void);
void sub_000D58C0(void);
void sub_000D5D30(void);
void sub_000D64A0(void);
void sub_000D4B60(void);
void sub_000D4BC0(void);
void sub_000D4C10(void);
void sub_000D4C70(void);
void sub_000D4E80(void);
void sub_000D5070(void);
void sub_000D50D0(void);
void sub_000D5120(void);
void sub_000D5170(void);
void sub_000D60A0(void);
void sub_000D51D0(void);
void sub_000D5200(void);
void sub_000D5220(void);
void sub_000D5280(void);
void sub_000D52C0(void);
void sub_000D6100(void);
void sub_000D4270(void);
void sub_000D4740(void);
void sub_000D4860(void);
void sub_000D47B0(void);
void sub_000D47E0(void);
void sub_000D48A0(void);
void sub_000D48C0(void);
void sub_000D49E0(void);
void sub_000D4A50(void);
void sub_000D4A90(void);
void sub_000D4AD0(void);
void sub_000D4080(void);
void sub_000D4110(void);
void sub_000D4150(void);
void sub_000D4170(void);
void sub_000D41A0(void);
void sub_000D4420(void);
void sub_000D44D0(void);
void sub_000D4770(void);
void sub_000D4820(void);
void sub_000D4A10(void);
void sub_000D4B10(void);
void sub_000D4DD0(void);
void sub_000D4E40(void);
void sub_000D4EA0(void);
void sub_000D4F40(void);
void sub_000D5010(void);
void sub_0010E810(void); void hash_glue_three_pools_construct(void); int hash_writes_three_pools_construct(GuestRange *, int);
void sub_0010E3F0(void);
void sub_00109F70(void);
void sub_00029B30(void);
void sub_000DAAF0(void);
void sub_000E4470(void); void small_glue_script_release_front_buffer(void);
void sub_000E4490(void); void small_glue_script_disable_back_buffer(void);
void sub_000E44A0(void); void small_glue_script_clear_color_buffer(void); int small_writes_script_clear_color_buffer(GuestRange *, int);
void sub_000E4B30(void); void small_glue_script_register_debug(void);
void sub_000E44C0(void); void small_glue_script_register_buffers(void);
void sub_000E4320(void); void small_glue_script_register_light(void);
void sub_000E3E20(void); void small_glue_script_register_fog(void);
void sub_000DDA00(void); void small_glue_script_register_driver_more(void);
void sub_000DCF00(void); void small_glue_script_register_driver(void);
void sub_000DDC10(void); void small_glue_script_driver_call(void);
void sub_000E3C00(void); void small_glue_script_set_gamma_ramp(void);
void sub_000E3BE0(void); void small_glue_script_set_frame(void);
void sub_000E3AF0(void); void small_glue_script_get_video_mode(void);
void sub_000E3980(void); void small_glue_script_get_screen_ratio(void);
void sub_000DAAE0(void); void small_glue_title_run(void);
void sub_000E5850(void); void small_glue_title_ask_about(void); int small_writes_title_ask_about(GuestRange *, int);
void sub_000D9C20(void); void small_glue_console_language(void);
void sub_000D8400(void); void small_glue_region_date_format(void);
void sub_000D8340(void); void small_glue_date_write(void);
void sub_000D9C30(void); void small_glue_region_for_scripts(void);
void sub_000D80B0(void); void small_glue_memory_largest_piece(void);
void sub_000D9FA0(void); void small_glue_disc_file_read(void);
void sub_000DA000(void); void small_glue_disc_file_seek(void);
void sub_000DA020(void); void small_glue_disc_file_size(void);
void sub_000DA030(void); void small_glue_disc_file_open(void);
void sub_000DA0F0(void); void small_glue_disc_file_close(void);
void sub_000DA8D0(void); void small_glue_thread_event_create(void);
void sub_000DA950(void); void small_glue_thread_event_construct(void);
void sub_000DABB0(void); void small_glue_title_note_start(void);
void sub_000DA920(void); void small_glue_thread_event_wait(void);
void sub_000D9B10(void); void small_glue_object_250b00_create(void);
void sub_0006BD50(void); void objects_glue_script_mission_active(void);
void sub_0006C180(void); void objects_glue_script_mission_call(void);
void sub_0006C290(void); void objects_glue_script_mission_register_type(void);
void sub_0006C6A0(void); void objects_glue_player_tags_update(void);
void sub_0006C8F0(void); void objects_glue_script_add_missions(void);
void sub_0006DEA0(void); void objects_glue_objective_call_for(void);
void sub_0006DF10(void); void objects_glue_objective_start(void);
void sub_0006DF50(void); void objects_glue_objective_stop(void);
void sub_0006E070(void); void objects_glue_objective_22b8ec_construct(void);
void sub_0006E0E0(void); void objects_glue_objective_of_number_construct(void);
void sub_0006F2B0(void); void objects_glue_objective_of_another_construct(void);
void sub_00015350(void); void objects_glue_character_carried_make(void);
void sub_00042680(void); void objects_glue_skinned_thing_find_material(void); int objects_writes_skinned_thing_find_material(GuestRange *, int);
void sub_0003BBD0(void); void objects_glue_vehicle_wheels_step(void);
void sub_0002F8C0(void); void objects_glue_characters_late_step(void);
void sub_000266F0(void); void objects_glue_behaviour_end_and_resume(void);
void sub_00058ED0(void); void objects_glue_side_model_bring_out(void);
void sub_0005AAC0(void); void objects_glue_watching_table_message(void);
void sub_0001B300(void); void objects_glue_behaviour_event(void);
void sub_000417C0(void); void objects_glue_script_value_read(void);
void sub_0006C870(void); void memory_glue_object_holder_ring_clear(void);
void sub_00035170(void); void objects_glue_carried_step(void);
void sub_00067040(void); void objects_glue_nearest_keep(void);
void sub_000496B0(void); void objects_glue_script_buildings_call(void);
void sub_00030AB0(void); void objects_glue_script_actors_call(void);

/* The readable versions, behind the guest ABI. */
void strcrc_glue(void);           int strcrc_writes(GuestRange *, int);
void rng_glue_set_seed(void);     int rng_writes(GuestRange *, int);
void rng_glue_below(void);
void rng_glue_unit(void);
void rng_glue_in_range_float(void);
void rng_glue_in_range_int(void);
void hash_find_glue(void);        int hash_find_writes(GuestRange *, int);
void hooks_glue_ignore_two_args(void); int hooks_writes_none(GuestRange *, int);
void vecmath_glue_sqrt(void);
void containers_glue_erase_133f50(void);
void containers_glue_probe_table_find(void);
void containers_glue_record_table_find(void);
void containers_glue_dword3_array_erase(void); int containers_writes_dword3_array_erase(GuestRange *, int);
void containers_glue_node_list_erase(void);
void objects_glue_spring_step(void);
void matrix_glue_vec4_transform_point_sse(void);
void matrix_glue_multiply_affine_sse(void);
void sub_001DF9B0(void); void matrix_glue_multiply_full(void); int matrix_writes_multiply_full(GuestRange *, int);
void matrix_glue_quat_to_mat3x4(void);
void matrix_glue_quat_multiply_sse(void);
void matrix_glue_rotate_by_quat_sse(void);
void sub_00189A10(void); void matrix_glue_indexed_shape_transform(void); int matrix_writes_indexed_shape_transform(GuestRange *, int);
void sub_00184770(void); void matrix_glue_copy_shape_fields(void); int matrix_writes_copy_shape_fields(GuestRange *, int);
void vecmath_glue_mat3_to_quat(void);
void containers_glue_make_room(void);
void objects_glue_kind_is_3(void);
void objects_glue_kind_is_2(void);
void objects_glue_item_register(void);
void objects_glue_pool_entry_init(void);
void objects_glue_entry_pool_add(void);
void matrix_glue_multiply_inverse_rigid_sse(void);
void small_glue_float_1c(void);
void small_glue_dword_50(void);
void small_glue_dword_20(void);
void small_glue_nonzero_40(void);
void small_glue_zero_word_28(void);
void small_glue_nonzero_10c(void);
void small_glue_addr_334(void);
void small_glue_const_7(void);
void small_glue_const_5(void);
void small_glue_child_10_plus_2c(void);
void small_glue_parent_4_field_28(void);
void small_glue_owner_4a28_field_4b4(void);
void small_glue_pair_first(void);
void small_glue_pair_second(void);
void small_glue_pair_next_index(void);
void small_glue_find_record_f0(void);
void small_glue_integrate_1c(void);
void small_glue_copy_16(void);
void small_glue_lod_index(void);
void containers_glue_attribute_lookup(void);
void containers_glue_node_attribute_4(void);
void containers_glue_list_message(void);
void small_glue_const_0(void);
void small_glue_flags_235c84(void);
void small_glue_field_10_if_4(void);
void small_glue_has_flags_7c(void);
void small_glue_record24_field_14(void);
void small_glue_is_message_17440(void);
void small_glue_in_record40_table(void);
void small_glue_message_record40(void);
void small_glue_filters_interact(void);
void matrix_glue_point_velocity(void);
void containers_glue_pair_set_add(void);
void matrix_glue_closest_point_on_segment(void);
void matrix_glue_capsule_world_bounds(void);
void vecmath_glue_unpack_quat48(void);
void small_glue_const_13(void);
void small_glue_const_4(void);
void small_glue_const_6(void);
void small_glue_self(void);
void small_glue_byte_getter(void);
void sub_0003BF80(void);
void sub_0014A2F0(void); void small_glue_update_if_less(void); int small_writes_update_if_less(GuestRange *, int);
void sub_0014A1D0(void); void small_glue_update_pair_if_less(void); int small_writes_update_pair_if_less(GuestRange *, int);
void sub_000B40B4(void); void vecmath_glue_neg_scaled_i64(void); int vecmath_writes_neg_scaled_i64(GuestRange *, int);
void sub_00143034(void); void small_glue_indirect_get(void);
void sub_00143583(void); void small_glue_indirect_pointer_get(void);
void sub_0014356F(void); void small_glue_query_performance_frequency(void); int small_writes_query_performance_frequency(GuestRange *, int);
#define sub_0013F84B frnd
void sub_0013F84B(void); void small_glue_frnd(void); int small_writes_frnd(GuestRange *, int);
void sub_001E0180(void); void small_glue_float_to_i32(void);
#define sub_001DD430 D3DResource_GetType
void sub_001DD430(void); void small_glue_resource_type_status(void); int small_writes_none(GuestRange *, int);
void sub_00197160(void); void strcrc_glue_lua_token_index(void); int strcrc_writes_lua_token_index(GuestRange *, int);
void sub_00197470(void); void small_glue_tag_dispatch(void);
void sub_00190BD0(void); void small_glue_indexed_read(void);
void sub_00197A90(void); void small_glue_list_search(void);
void sub_0019FD10(void); void small_glue_list_sum(void);
void sub_0020C8F0(void); void objects_glue_state_update(void); int objects_writes_state_update(GuestRange *, int);
void small_glue_addr_10(void);
void small_glue_addr_60(void);
void small_glue_addr_274(void);
void small_glue_addr_28c(void);
void small_glue_addr_348(void);
void small_glue_float_6c(void);
void small_glue_zero_18(void);
void small_glue_nothing_3args(void);
void small_glue_outer_from_14(void);
void small_glue_clear_44(void);
void small_glue_child_24_has_8(void);
void small_glue_child_10_set_38(void);
void small_glue_is_message_12b7e0(void);
void small_glue_is_message_11a110(void);
void small_glue_is_message_7f380(void);
void memstr_glue_copy48(void);
void small_glue_layer_value(void);
void small_glue_find_ptr_with_4(void);
void small_glue_highest_bit(void);
void small_glue_position(void);
void small_glue_bucket_unlink(void);
void small_glue_record40_owner(void);
void objects_glue_item_is_special(void);
void containers_glue_parent_attribute(void);
void containers_glue_heap_sift_up(void);
void containers_glue_heap_pop(void);
void objects_glue_clock_seconds(void);
void vecmath_glue_vec3_no_nan(void);
void small_glue_const_15(void);
void sub_0018D910(void); void small_glue_display_rb_transforms_constant(void); int small_writes_none(GuestRange *, int);
void sub_00190AC0(void); void small_glue_short_span_index(void); int small_writes_none(GuestRange *, int);
void sub_00190AD0(void); void small_glue_record_index_from_span(void);
void sub_00190E40(void); void small_glue_lookup_span_link(void);
void sub_00195BB0(void); void small_glue_compare_record_kind(void);
void sub_00190C70(void); void small_glue_span_entry_kind_match(void);
void sub_00190C00(void); void small_glue_span_table_value(void);
void sub_0013F5C4(void); void small_glue_float_exponent_mask(void);
void sub_0013F551(void); void small_glue_set_stack_float_control(void); int small_writes_stack_float_control(GuestRange *, int);
void sub_000B6B70(void); void small_glue_lowest_bit_index(void);
void sub_00195B90(void); void small_glue_power_of_two_at_least(void);
void sub_0013F420(void); void small_glue_zero_float_result(void);
void small_glue_addr_2fc(void);
void small_glue_field_c_is(void);
void small_glue_ratio_d8_dc(void);
void small_glue_flags_by_f4(void);
void small_glue_mode_check(void);
void small_glue_list_contains(void);
void small_glue_find_entry8(void);
void small_glue_inherited_flags(void);
void small_glue_handle_inherited_flags(void);
void small_glue_objects_interact(void);
void small_glue_set_40(void);
void small_glue_is_message_136380(void);
void sub_00136C90(void); void small_glue_is_message_136c90(void);
void sub_00133B20(void); void small_glue_is_message_133b20(void);
void sub_00135970(void); void small_glue_is_message_135970(void);
void sub_0008C190(void); void small_glue_type_flag_bit_clear(void);
void matrix_glue_box_support_vertex(void);
void objects_glue_quad_buffer_add(void);
void objects_glue_quad_buffer_add_1colour(void);
void objects_glue_curve_sample(void);
void matrix_glue_sphere_transform(void);
void small_glue_lod_blend(void);
void objects_glue_velocity_step(void);
int small_writes_arg0_98(GuestRange *, int);
int objects_writes_arg1_vec3(GuestRange *, int);
int objects_writes_arg1_4(GuestRange *, int);
int objects_writes_quad_buffer(GuestRange *, int);
void sub_000B0DB0(void); void objects_glue_quad_alpha_scale_set(void); int objects_writes_quad_alpha_scale(GuestRange *, int);
int small_writes_ecx_ac_4(GuestRange *, int);
int small_writes_handle_ac_4(GuestRange *, int);
int small_writes_ecx_40_16(GuestRange *, int);
int containers_writes_heap_sift_up(GuestRange *, int);
int containers_writes_heap_pop(GuestRange *, int);
int vecmath_writes_arg0_byte(GuestRange *, int);
int memstr_writes_copy48(GuestRange *, int);
int small_writes_arg0_12(GuestRange *, int);
int small_writes_bucket_unlink(GuestRange *, int);
int small_writes_ecx_44_4(GuestRange *, int);
int small_writes_child_10_38(GuestRange *, int);
int vecmath_writes_arg0_vec4(GuestRange *, int);
int matrix_writes_arg2_box(GuestRange *, int);
int matrix_writes_box_bounds_vectors(GuestRange *, int);
int matrix_writes_arg3_vec4(GuestRange *, int);
int containers_writes_pair_set_add(GuestRange *, int);
int small_writes_arg0_byte(GuestRange *, int);
int matrix_writes_arg1_vec4(GuestRange *, int);
int containers_writes_list_message(GuestRange *, int);
int small_writes_ecx_16(GuestRange *, int);
int small_writes_ecx_1c_4(GuestRange *, int);
int small_writes_none(GuestRange *, int);
void sub_00106280(void);
void sub_000D49A0(void); void sub_000D4DF0(void); void sub_000E5B00(void); void sub_00093290(void);
void sub_000472E0(void); void sub_00018FF0(void); void sub_000508D0(void); void sub_0004F7A0(void);
void sub_00050E70(void); void sub_00059560(void); void sub_0007E880(void);
void damage_glue_record_copy(void); int damage_writes_record(GuestRange *, int);
void damage_glue_record_source_word(void); int damage_writes_none(GuestRange *, int);
void damage_glue_linked_flag_bit1(void);
void damage_glue_set_0xe8_unless_state(void); int damage_writes_0xe8(GuestRange *, int);
void damage_glue_remember_hit_vector(void); int damage_writes_hit_vector(GuestRange *, int);
void damage_glue_gauge_set(void); void damage_glue_gauge_drain(void); int damage_writes_gauge(GuestRange *, int);
void sub_000D8E80(void); void sub_000D8FF0(void); void sub_00092330(void);
void sub_00092EF0(void); void vecmath_glue_spline_path_describe(void);
void vecmath_glue_spline_eval(void); int vecmath_writes_spline_eval(GuestRange *, int);
void vecmath_glue_spline_eval_at(void); int vecmath_writes_spline_eval_at(GuestRange *, int);
void vecmath_glue_spline_path_point(void); int vecmath_writes_spline_path_point(GuestRange *, int);
void sub_001A7480(void); void view_glue_draw_list_append_11801(void); int view_writes_draw_list_append_11801(GuestRange *, int);
void sub_001342B0(void); void containers_glue_inline_make_room(void); int containers_writes_inline_make_room(GuestRange *, int);
void sub_0001E770(void); void containers_glue_sized_qword_array_erase(void); int containers_writes_sized_qword_array_erase(GuestRange *, int);
void sub_001317E0(void); void geometry_glue_pivot_set_angle(void); int geometry_writes_pivot_set_angle(GuestRange *, int);
void sub_0012B280(void); void geometry_glue_pivot_controller_set(void); int geometry_writes_pivot_controller_set(GuestRange *, int);
void sub_00134340(void); void containers_glue_inline_dword_array_append_from(void);
void sub_00134450(void); void containers_glue_inline_ids_find_or_append(void); int containers_writes_inline_ids_find_or_append(GuestRange *, int);
void sub_001344C0(void); void containers_glue_inline_ids_erase_value(void); int containers_writes_inline_ids_erase_value(GuestRange *, int);
void sub_00180A30(void); void containers_glue_class_merge(void); int containers_writes_class_merge(GuestRange *, int);
void sub_00180AF0(void); void containers_glue_class_resolve_all(void); int containers_writes_class_resolve_all(GuestRange *, int);
void sub_000DFED0(void); void view_glue_frustum_sphere_test(void); int view_writes_frustum_sphere_test(GuestRange *, int);
void sub_000DF0E0(void); void view_glue_frustum_box_test(void); int view_writes_frustum_box_test(GuestRange *, int);
void sub_000E5970(void); void vecmath_glue_uv_transform_build(void); int vecmath_writes_uv_transform(GuestRange *, int);
void sub_000CE410(void); void sub_000CDF40(void);
void sub_000CED40(void);
void sub_000D5B00(void);
void animation_glue_quat_interp(void); int animation_writes_quat_interp(GuestRange *, int);
void sub_000CDDA0(void);
void animation_glue_quat_track_sample(void); int animation_writes_quat_track_sample(GuestRange *, int);
void sub_000CF390(void);
void sub_000CB630(void); void animation_glue_clip_pose_skin(void); int animation_writes_clip_pose_skin(GuestRange *, int);
void animation_glue_track_entry(void); int animation_writes_track_entry(GuestRange *, int);
void sub_000CB330(void);
void animation_glue_clip_sample(void); int animation_writes_clip_sample(GuestRange *, int);
void sub_000CC970(void);
void animation_glue_channel_resample(void); int animation_writes_channel_resample(GuestRange *, int);
void sub_000CCD90(void);
void animation_glue_animator_tick(void); int animation_writes_animator_tick(GuestRange *, int);
void sub_000883A0(void);
void locomotion_glue_speed_band_select(void); int locomotion_writes_speed_band_select(GuestRange *, int);
void sub_00056DC0(void);
void locomotion_glue_drive(void); int locomotion_writes_drive(GuestRange *, int);
void sub_000CC780(void);
void sub_000FA080(void); void animation_glue_clip_keeper_put_away(void); int animation_writes_decline(GuestRange *, int);
void sub_000FA100(void); void animation_glue_clip_keeper_take_up(void);
void sub_000FA2E0(void); void animation_glue_clip_event_pass(void);
void sub_00108B90(void); void animation_glue_clip_event_do(void);
void sub_00111CE0(void); void animation_glue_scripted_scene_step(void);
void animation_glue_clip_start(void); int animation_writes_clip_start(GuestRange *, int);
void sub_000CF570(void); void animation_glue_track_entry_pose(void);
void sub_000CF670(void); void animation_glue_blend_tracks_make(void);
void sub_000CB490(void); void animation_glue_channel_pose_at(void);
int movement_state_writes_decline(GuestRange *, int);
void sub_000CBB30(void);
void animation_glue_channel_sample(void); int animation_writes_channel_sample(GuestRange *, int);
void sub_000CF470(void);
void animation_glue_track_entry_cursor(void); int animation_writes_track_entry_cursor(GuestRange *, int);
void sub_000CF080(void);
void animation_glue_curve_block_sample(void); int animation_writes_curve_block_sample(GuestRange *, int);
void sub_000CF050(void); void sub_000CBAB0(void);
void animation_glue_block_curve_sample(void); int animation_writes_block_curve_sample(GuestRange *, int);
void animation_glue_sampler_block_rearm(void); int animation_writes_sampler_block_rearm(GuestRange *, int);
void anim_glue_step_track_sample(void); void anim_glue_curve_track_sample(void); int anim_writes_arg1_word(GuestRange *, int);
void animation_glue_clip_key_range(void); int animation_writes_clip_key_range(GuestRange *, int);
void sub_000CD0B0(void); void vecmath_glue_vec3_track_sample(void); int vecmath_writes_arg1_vec3(GuestRange *, int);
void sub_000CD850(void); void vecmath_glue_float_vec3_track_sample(void); int vecmath_writes_float_vec3_track_sample(GuestRange *, int);
void sub_000CCDC0(void); void vecmath_glue_vec3_key_pack(void); int vecmath_writes_vec3_key(GuestRange *, int);
void sub_000CE9E0(void); void anim_glue_texture_anim_eval(void); int anim_writes_texture_anim_eval(GuestRange *, int);
void sub_000933E0(void); void anim_glue_texture_anim_player_update(void); int anim_writes_texture_anim_player_update(GuestRange *, int);
void sub_000CEB80(void); void anim_glue_material_anim_apply(void); int anim_writes_material_anim_apply(GuestRange *, int);
void sub_0011DAC0(void); void anim_glue_material_anim_play(void); int anim_writes_material_anim_play(GuestRange *, int);
void sub_0011DC50(void); void anim_glue_material_anim_message(void); int anim_writes_material_anim_message(GuestRange *, int);
void sub_000A5600(void); void sub_0008C290(void); void sub_000A56C0(void); void sub_000A56F0(void); void sub_0003F8D0(void);
void sub_00051010(void); void abilities_glue_as_rigid_body(void);
void sub_00061A90(void); void abilities_glue_as_target_reticle(void);
void abilities_glue_pk_is_kind(void); int abilities_writes_none(GuestRange *, int); void abilities_glue_as_kind_b1401582(void);
void abilities_glue_pk_mode_allows(void); void abilities_glue_pk_mode_count(void); void abilities_glue_sign_of(void);
void sub_000A58A0(void); void abilities_glue_pk_steer(void); int abilities_writes_pk_steer(GuestRange *, int);
void sub_0006E7D0(void); void sub_0006E970(void); void containers_glue_sorted_ids_lower_bound(void); int containers_writes_arg0_word(GuestRange *, int);
void containers_glue_sorted_ids_subtract(void); int containers_writes_sorted_ids_subtract(GuestRange *, int);
void sub_00015600(void); void sub_00015620(void); void sub_0004A350(void);
void sub_0005C260(void); void abilities_glue_as_lockable_object(void);
void sub_00018BD0(void); void abilities_glue_as_kind_883240fc(void);
void sub_00018BF0(void); void abilities_glue_as_kind_00679937(void);
void sub_0004DC90(void); void abilities_glue_as_kind_71c8df8f(void);
void sub_00019D40(void); void abilities_glue_character_state_pass_28(void);
void sub_00062530(void); void abilities_glue_as_pk_ability(void);
void sub_00053FB0(void); void abilities_glue_as_steered_ability(void);
void sub_00053FD0(void); void abilities_glue_as_stick_mover(void);
void sub_00081A30(void); void abilities_glue_is_of_kind_684ceb37(void);
void sub_00081A50(void); void abilities_glue_is_of_kind_00679937(void);
void abilities_glue_as_kind_1975bced(void); void abilities_glue_as_kind_54473a6e(void); void abilities_glue_as_kind_6e347c52(void);
void sub_000112E0(void); void abilities_glue_sub_0x110_field_18(void);
void sub_0001E330(void); void sub_0001E3C0(void); void damage_glue_best_slot_offer(void); int damage_writes_best_slot_offer(GuestRange *, int);
void sub_0001E4E0(void); void damage_glue_ability_use(void);
void sub_0001E5D0(void); void damage_glue_ability_set_fallback(void);
void sub_0001E630(void); void damage_glue_ability_fallback_choose(void);
void sub_0001E9B0(void); void damage_glue_ability_keeper_step(void);
void sub_000595B0(void); void damage_glue_filling_gauge_construct(void); int damage_writes_filling_gauge_construct(GuestRange *, int);
void sub_00059510(void); void damage_glue_filling_gauge_wait(void); int damage_writes_filling_gauge_wait(GuestRange *, int);
void sub_00015820(void); void damage_glue_damage_record_init(void); int damage_writes_damage_record_init(GuestRange *, int);
void sub_00079BF0(void); void damage_glue_blast_push(void);
void sub_00079B50(void); void damage_glue_blast_hurt(void); int damage_writes_blast(GuestRange *, int);
void damage_glue_tagged_reset(void); int damage_writes_tagged_reset(GuestRange *, int);
void sub_0001E6D0(void); void damage_glue_best_slot_forget_offered(void); int damage_writes_best_slot_forget_offered(GuestRange *, int);
void sub_000DA4D0(void); void memory_glue_heap_alloc(void); int memory_writes_heap_alloc(GuestRange *, int);
void sub_000D97F0(void); void memory_glue_heap_alloc_or_grow(void); int memory_writes_heap_alloc_or_grow(GuestRange *, int);
void sub_000D98A0(void); void memory_glue_heap_construct_with_region(void); int memory_writes_heap_construct_with_region(GuestRange *, int);
void sub_0006B6F0(void); void memory_glue_heap_alloc_16(void); int memory_writes_heap_alloc_16(GuestRange *, int);
void sub_0006B6D0(void); void memory_glue_allocate_aligned(void); int memory_writes_allocate_aligned(GuestRange *, int);
void sub_0005C750(void); void memory_glue_vector_with_resource_init(void); int memory_writes_vector_with_resource_init(GuestRange *, int);
void sub_00066060(void); void memory_glue_hash_table_init_three_words(void); int memory_writes_hash_table_init_three_words(GuestRange *, int);
void sub_0006DBA0(void); void memory_glue_marked_things_create(void); int memory_writes_marked_things_create(GuestRange *, int);
void sub_00066B50(void); void memory_glue_timed_nodes_step(void);
void sub_00066AA0(void); void memory_glue_lasting_nodes_step(void);
void sub_00066C50(void); void memory_glue_timed_node_lists_init(void); int memory_writes_timed_node_lists_init(GuestRange *, int);
void sub_0006A090(void); void memory_glue_script_functions_init(void); int memory_writes_script_functions_init(GuestRange *, int);
void sub_00066290(void); void memory_glue_pair_table_object_init(void); int memory_writes_pair_table_object_init(GuestRange *, int);
void sub_0005ACF0(void); void memory_glue_hash_table_init_five_words(void); int memory_writes_hash_table_init_five_words(GuestRange *, int);
void sub_000308C0(void); void memory_glue_lua_reference_set_construct(void); int memory_writes_lua_reference_set_construct(GuestRange *, int);
void sub_000B9F30(void); void memory_glue_vector_reserve(void); int memory_writes_vector_reserve(GuestRange *, int);
void sub_000B9FA0(void); void memory_glue_vector_reserve_double(void); int memory_writes_vector_reserve_double(GuestRange *, int);
void sub_000B9460(void); void memory_glue_class_members_of_type_13(void);
void sub_000B93D0(void); void memory_glue_class_members_of_type_12(void);
void sub_000B8420(void); void memory_glue_class_230e90_new(void); int memory_writes_class_230e90_new(GuestRange *, int);
void sub_000B9990(void); void memory_glue_probe_table8_destroy(void); int memory_writes_probe_table8_destroy(GuestRange *, int);
void sub_000B9950(void); void memory_glue_probe_table8_construct(void); int memory_writes_probe_table8_construct(GuestRange *, int);
void sub_00093190(void); void memory_glue_animated_state_construct(void); int memory_writes_animated_state_construct(GuestRange *, int);
void sub_000954F0(void); void memory_glue_key_table8_construct(void); int memory_writes_key_table8_construct(GuestRange *, int);
void sub_001103B0(void); void memory_glue_live_object_table_construct(void); int memory_writes_live_object_table_construct(GuestRange *, int);
void sub_001103F0(void); void memory_glue_live_object_table_destroy(void); int memory_writes_live_object_table_destroy(GuestRange *, int);
void sub_00113930(void); void memory_glue_counting_table_construct(void); int memory_writes_counting_table_construct(GuestRange *, int);
void sub_00113A30(void); void memory_glue_two_key_tables_construct(void); int memory_writes_two_key_tables_construct(GuestRange *, int);
void sub_00113A50(void); void memory_glue_two_key_tables_destroy(void); int memory_writes_two_key_tables_destroy(GuestRange *, int);
void sub_00113A70(void); void memory_glue_words_and_table_construct(void); int memory_writes_words_and_table_construct(GuestRange *, int);
void sub_00113AA0(void); void memory_glue_words_and_table_destroy(void); int memory_writes_words_and_table_destroy(GuestRange *, int);
void sub_00115F60(void); void memory_glue_record_tables_open(void); int memory_writes_record_tables_open(GuestRange *, int);
void sub_00110030(void); void memory_glue_vector48_destroy(void); int memory_writes_vector48_destroy(GuestRange *, int);
void sub_0010FED0(void); void memory_glue_vector48_insert(void); int memory_writes_vector48_insert(GuestRange *, int);
void sub_0010FF70(void); void memory_glue_track_vector48_construct(void);
void sub_00110800(void); void memory_glue_texture_animation_delete(void);
void sub_00111AB0(void); void memory_glue_probe_delete(void);
void sub_00090A30(void); void memory_glue_key_table16_construct(void); int memory_writes_key_table16_construct(GuestRange *, int);
void sub_000A71F0(void); void memory_glue_aim_holder_construct(void); int memory_writes_aim_holder_construct(GuestRange *, int);
void sub_000BC370(void); void memory_glue_vector_push(void); int memory_writes_vector_push(GuestRange *, int);
void sub_00181520(void); void memory_glue_vector_manager_alloc(void); int memory_writes_vector_manager_alloc(GuestRange *, int);
void sub_000DA8B0(void); void memory_glue_heap_alloc_fixed(void); int memory_writes_heap_alloc_fixed(GuestRange *, int);
void sub_00038120(void); void memory_glue_dword_vector_init(void); int memory_writes_dword_vector_init(GuestRange *, int);
void sub_00095220(void); void memory_glue_triple_vector_init(void); int memory_writes_triple_vector_init(GuestRange *, int);
void sub_0005A200(void); void memory_glue_record_table_init(void); int memory_writes_record_table_init(GuestRange *, int);
void sub_00039020(void); void memory_glue_keyed_dword_vector_init(void); int memory_writes_keyed_dword_vector_init(GuestRange *, int);
void sub_00012360(void); void memory_glue_vector_of_counted_words(void);
void sub_00037340(void); void memory_glue_seeded_vector_construct(void); int memory_writes_seeded_vector_construct(GuestRange *, int);
void sub_00039180(void); void memory_glue_keyed_tables_find(void); int memory_writes_keyed_tables_find(GuestRange *, int);
void sub_000392D0(void); void memory_glue_keyed_entries_look_up(void);
void sub_000896C0(void); void memory_glue_class_22e94c_init(void); int memory_writes_class_22e94c_init(GuestRange *, int);
void sub_0008DBB0(void); void memory_glue_class_22eddc_init(void); int memory_writes_class_22eddc_init(GuestRange *, int);
void sub_00092060(void); void memory_glue_spawn_keeper_destroy(void); int memory_writes_decline(GuestRange *, int);
void sub_00092000(void); void memory_glue_spawn_keeper_construct(void); int memory_writes_decline(GuestRange *, int);
void sub_00097140(void); void memory_glue_triple_vector_pair_create(void); int memory_writes_triple_vector_pair_create(GuestRange *, int);
void sub_000971A0(void); void memory_glue_triple_vector_pair_destroy(void); int memory_writes_triple_vector_pair_destroy(GuestRange *, int);
void sub_000918D0(void); void memory_glue_start_up_tables_destroy(void);
void sub_00091870(void); void memory_glue_start_up_tables_construct(void); int memory_writes_start_up_tables_construct(GuestRange *, int);
void sub_00096130(void); void memory_glue_record_keeper_construct(void); int memory_writes_record_keeper_construct(GuestRange *, int);
void sub_00096660(void); void memory_glue_record_keeper_destruct(void);
void sub_00096400(void); void memory_glue_record_keeper_hand_out(void);
void sub_00097570(void); void memory_glue_triple_vector_pair_release(void); int memory_writes_triple_vector_pair_release(GuestRange *, int);
void sub_000E4770(void); void memory_glue_vector_table_init(void); int memory_writes_vector_table_init(GuestRange *, int);
void sub_00108F20(void); void memory_glue_object_108f20_init(void); int memory_writes_object_108f20_init(GuestRange *, int);
void sub_0001EB70(void); void memory_glue_class_227378_init(void); int memory_writes_class_227378_init(GuestRange *, int);
void sub_000C70B0(void); void memory_glue_one_list_append(void); int memory_writes_one_list_append(GuestRange *, int);
void sub_000C7020(void); void memory_glue_words_48_remove(void); int memory_writes_words_48_remove(GuestRange *, int);
void sub_000C7070(void); void memory_glue_words_48_append(void); int memory_writes_words_48_append(GuestRange *, int);
void sub_000BB160(void); void memory_glue_fourth_list_append(void); int memory_writes_fourth_list_append(GuestRange *, int);
void sub_000BB1A0(void); void memory_glue_third_list_append(void); int memory_writes_third_list_append(GuestRange *, int);
void sub_000BBB70(void); void memory_glue_third_list_close_up(void); int memory_writes_third_list_close_up(GuestRange *, int);
void sub_000BBC50(void); void memory_glue_three_lists_close_up(void); int memory_writes_three_lists_close_up(GuestRange *, int);
void sub_000B8F90(void); void memory_glue_place_table_object_construct(void); int memory_writes_place_table_object_construct(GuestRange *, int);
void sub_000BB1E0(void); void memory_glue_second_list_append(void); int memory_writes_second_list_append(GuestRange *, int);
void sub_000BB220(void); void memory_glue_first_list_append(void); int memory_writes_first_list_append(GuestRange *, int);
void sub_000BB260(void); void memory_glue_word_vector_destroy(void); int memory_writes_word_vector_destroy(GuestRange *, int);
void sub_00132310(void); void memory_glue_entity_holder_take_listener(void); int memory_writes_entity_holder_take_listener(GuestRange *, int);
void sub_000C35C0(void); void memory_glue_keyed_pairs_add(void); int memory_writes_keyed_pairs_add(GuestRange *, int);
void sub_00122C70(void); void memory_glue_film_memory_take(void); int memory_writes_film_memory_take(GuestRange *, int);
void sub_00122C90(void); void memory_glue_film_memory_give_back(void); int memory_writes_film_memory_give_back(GuestRange *, int);
void sub_001247E0(void); void memory_glue_stand_in_make_body(void); int memory_writes_stand_in_make_body(GuestRange *, int);
void sub_001256F0(void); void memory_glue_ragdoll_keeper_resize(void); int memory_writes_decline(GuestRange *, int);
void sub_00125800(void); void memory_glue_ragdoll_keeper_resize_generic(void);
void sub_00125460(void); void memory_glue_ragdoll_keeper_find(void);
void sub_001254C0(void); void memory_glue_ragdoll_keeper_find_generic(void);
void sub_00125640(void); void memory_glue_ragdoll_list_find(void); int memory_writes_ragdoll_list_find(GuestRange *, int);
void sub_00125680(void); void memory_glue_ragdoll_list_has(void);
void sub_001256C0(void); void memory_glue_ragdoll_list_erase_at(void); int memory_writes_ragdoll_list_erase_at(GuestRange *, int);
void sub_00125A70(void); void memory_glue_ragdoll_keeper_destroy(void);
void sub_00125C10(void); void ragdoll_glue_keeper_take_back(void);
void sub_00125C70(void); void memory_glue_ragdoll_keeper_construct(void);
void sub_00011D50(void); void memory_glue_four_arrays_delete(void);
void sub_00036710(void); void memory_glue_flagged_twenty_insert(void);
void sub_00038E80(void); void memory_glue_keyed_five_insert(void);
void sub_00038F00(void); void memory_glue_keyed_pair_insert(void);
void sub_00038F60(void); void memory_glue_keyed_word_insert(void);
void sub_000398E0(void); void memory_glue_keyed_lists_gap(void);
void sub_00125CD0(void); void memory_glue_ragdoll_keeper_delete(void);
void sub_001258C0(void); void memory_glue_keeper_let_ragdoll_go(void);
void sub_0006C790(void); void memory_glue_two_rings_destroy(void);
void sub_00067150(void); void memory_glue_drawn_lists_add_thing(void);
void sub_00039BA0(void); void memory_glue_keyed_list_put(void);
void sub_0012A640(void); void memory_glue_owned_vector_append_at(void);
void sub_0012AD60(void); void memory_glue_body_attribute_set(void); int memory_writes_body_attribute_set(GuestRange *, int);
void sub_0012D2B0(void); void memory_glue_limb_set_listener(void); int memory_writes_limb_set_listener(GuestRange *, int);
void sub_00134FE0(void); void memory_glue_corner_body_add(void); int memory_writes_corner_body_add(GuestRange *, int);
void sub_000C3550(void); void memory_glue_keyed_pairs_copy(void); int memory_writes_keyed_pairs_copy(GuestRange *, int);
void sub_000C3620(void); void memory_glue_world_thing_construct(void); int memory_writes_world_thing_construct(GuestRange *, int);
void sub_000C01A0(void); void memory_glue_pair_description_destroy(void); int memory_writes_pair_description_destroy(GuestRange *, int);
void sub_000C4640(void); void memory_glue_body_group_add(void); int memory_writes_body_group_add(GuestRange *, int);
void sub_000C3A30(void); void memory_glue_body_group_remove(void); int memory_writes_body_group_remove(GuestRange *, int);
void sub_000BB350(void); void memory_glue_rigid_body_construct(void); int memory_writes_rigid_body_construct(GuestRange *, int);
void sub_000C4600(void); void memory_glue_island_pair_wait(void); int memory_writes_island_pair_wait(GuestRange *, int);
void sub_000C4710(void); void memory_glue_island_action_add(void); int memory_writes_island_action_add(GuestRange *, int);
void sub_000C46A0(void); void memory_glue_island_constraint_add(void); int memory_writes_island_constraint_add(GuestRange *, int);
void sub_000C4BE0(void); void memory_glue_island_destroy(void); int memory_writes_island_destroy(GuestRange *, int);
void sub_000C5780(void); void memory_glue_island_delete(void); int memory_writes_decline_island_delete(GuestRange *, int);
void sub_000B8FE0(void); void memory_glue_block_table_object_delete(void);
void sub_000C7DE0(void); void memory_glue_constraint_set_first_body(void); int memory_writes_constraint_set_first_body(GuestRange *, int);
void sub_000C7E30(void); void memory_glue_constraint_set_second_body(void); int memory_writes_constraint_set_second_body(GuestRange *, int);
void sub_000C7E90(void); void memory_glue_constraint_construct(void); int memory_writes_constraint_construct(GuestRange *, int);
void sub_000C7A00(void); void memory_glue_byte_list_put(void); int memory_writes_byte_list_put(GuestRange *, int);
void sub_000C0E90(void); void memory_glue_motion_delete(void); int memory_writes_physics_object_delete(GuestRange *, int);
void sub_000C22C0(void); void memory_glue_motion_231c88_delete(void);
void sub_000C6B00(void); void memory_glue_contact_handler_delete(void);
void sub_000C13F0(void); void memory_glue_engine_object_destroy(void); int memory_writes_engine_object_destroy(GuestRange *, int);
void sub_000BBEF0(void); void memory_glue_world_body_find_group(void);
void sub_000BC730(void); void memory_glue_world_join_add(void); int memory_writes_world_join_add(GuestRange *, int);
void sub_000BC2F0(void); void memory_glue_world_group_wake(void);
void sub_000BC280(void); void memory_glue_world_group_sleep(void);
void sub_000C13C0(void); void memory_glue_placement_cache_delete(void); int memory_writes_placement_cache_delete(GuestRange *, int);
void sub_000BB0A0(void); void memory_glue_search_clear_forward(void); int memory_writes_search_clear_forward(GuestRange *, int);
void sub_000BB050(void); void memory_glue_search_clear_88(void); int memory_writes_search_clear_88(GuestRange *, int);
void sub_000BB000(void); void memory_glue_search_clear_94(void); int memory_writes_search_clear_94(GuestRange *, int);
void sub_00097600(void); void memory_glue_vector_ensure_capacity(void); int memory_writes_vector_ensure_capacity(GuestRange *, int);
void sub_00063B40(void); void memory_glue_triple_vector_ensure_capacity(void); int memory_writes_triple_vector_ensure_capacity(GuestRange *, int);
void sub_00064270(void); void memory_glue_triple_vector_open_gap(void); int memory_writes_triple_vector_open_gap(GuestRange *, int);
void sub_00065630(void); void memory_glue_group_world_use(void); int memory_writes_group_world_use(GuestRange *, int);
void sub_00064F70(void); void memory_glue_triple_vector_insert(void); int memory_writes_triple_vector_insert(GuestRange *, int);
void sub_000D8970(void); void memory_glue_quad_vector_open_gap(void); int memory_writes_quad_vector_open_gap(GuestRange *, int);
void sub_000924D0(void); void memory_glue_sized_triples_open_gap(void); int memory_writes_sized_triples_open_gap(GuestRange *, int);
void sub_000D9060(void); void memory_glue_curve_table_prepare(void);
void sub_000CB8E0(void); void memory_glue_vector8_ensure_capacity(void); int memory_writes_vector8_ensure_capacity(GuestRange *, int);
void sub_0009DD20(void); void memory_glue_message_queue_ensure_capacity(void); int memory_writes_message_queue_ensure_capacity(GuestRange *, int);
void sub_000CBA30(void); void memory_glue_vector2_ensure_capacity(void); int memory_writes_vector2_ensure_capacity(GuestRange *, int);
void sub_000CB970(void); void memory_glue_vector18_ensure_capacity(void); int memory_writes_vector18_ensure_capacity(GuestRange *, int);
void sub_0010F5A0(void); void memory_glue_vector48_ensure_capacity(void); int memory_writes_vector48_ensure_capacity(GuestRange *, int);
void sub_000F0AA0(void); void memory_glue_chain_records_drop(void); int memory_writes_chain_records_drop(GuestRange *, int);
void sub_000CBDC0(void); void memory_glue_vector8_gap_open(void); int memory_writes_vector8_gap_open(GuestRange *, int);
void sub_000CBE80(void); void memory_glue_vector18_gap_open(void); int memory_writes_vector18_gap_open(GuestRange *, int);
void sub_0010F960(void); void memory_glue_vector48_gap_open(void); int memory_writes_vector48_gap_open(GuestRange *, int);
void sub_000CBFB0(void); void memory_glue_vector2_gap_open(void); int memory_writes_vector2_gap_open(GuestRange *, int);
void sub_000CC180(void); void memory_glue_sampler_block_resize(void); int memory_writes_decline_sampler_block_resize(GuestRange *, int);
void sub_000E46F0(void); void memory_glue_owned_vector_ensure_capacity(void); int memory_writes_owned_vector_ensure_capacity(GuestRange *, int);
void sub_0005C370(void); void memory_glue_vector_shift_insert(void); int memory_writes_vector_shift_insert(GuestRange *, int);
void sub_000361D0(void); void memory_glue_flagged_vector20_ensure(void); int memory_writes_flagged_vector20_ensure(GuestRange *, int);
void sub_000382E0(void); void memory_glue_keyed_five_vector_ensure(void); int memory_writes_keyed_five_vector_ensure(GuestRange *, int);
void sub_000383C0(void); void memory_glue_keyed_pair_vector_ensure(void); int memory_writes_keyed_pair_vector_ensure(GuestRange *, int);
void sub_00038490(void); void memory_glue_keyed_word_vector_ensure(void); int memory_writes_keyed_word_vector_ensure(GuestRange *, int);
void sub_00036490(void); void memory_glue_flagged_vector20_open_gap(void); int memory_writes_flagged_vector20_open_gap(GuestRange *, int);
void sub_00038A70(void); void memory_glue_keyed_five_vector_open_gap(void); int memory_writes_keyed_five_vector_open_gap(GuestRange *, int);
void sub_00038BF0(void); void memory_glue_keyed_pair_vector_open_gap(void); int memory_writes_keyed_pair_vector_open_gap(GuestRange *, int);
void sub_00038D30(void); void memory_glue_keyed_word_vector_open_gap(void); int memory_writes_keyed_word_vector_open_gap(GuestRange *, int);
void sub_000393D0(void); void memory_glue_keyed_vector_vector_ensure(void);
void sub_00129840(void); void memory_glue_owned_vector_open_gap(void); int memory_writes_owned_vector_open_gap(GuestRange *, int);
void sub_000E48B0(void); void memory_glue_object_doom(void); int memory_writes_object_doom(GuestRange *, int);
void sub_00095D50(void); void memory_glue_word_vector_insert_run(void);
void sub_00049F60(void); void memory_glue_vector_9c_append(void); int memory_writes_vector_9c_append(GuestRange *, int);
void sub_00089640(void); void memory_glue_vector_04_append(void); int memory_writes_vector_04_append(GuestRange *, int);
void sub_00095DC0(void); void memory_glue_vector_append_at(void); int memory_writes_vector_append_at(GuestRange *, int);
void sub_0008DB30(void); void memory_glue_group_member_add(void);
void sub_00095EE0(void); void memory_glue_record_keeper_add(void);
void sub_0009E360(void); void memory_glue_message_vector_insert(void);
void sub_0002FDD0(void); void memory_glue_vector_append_from(void);
void sub_00038A20(void); void memory_glue_vector_insert_at(void); int memory_writes_vector_insert_at(GuestRange *, int);
void sub_0003A8C0(void); void memory_glue_vector_append_by_insert(void);
void sub_0006EA40(void); void memory_glue_vector_insert_range(void); int memory_writes_vector_insert_range(GuestRange *, int);
void sub_00095F50(void); void memory_glue_word_vector_construct_copy(void); int memory_writes_word_vector_construct_copy(GuestRange *, int);
void sub_000F8B50(void); void memory_glue_node_run_release(void); int memory_writes_node_run_release(GuestRange *, int);
void sub_0002EB60(void); void memory_glue_node_run_release_c(void); int memory_writes_node_run_release_c(GuestRange *, int);
void sub_001226A0(void); void sub_00122910(void); void sub_00122780(void); void sub_00122AB0(void); void sub_00122850(void); void sub_00122B00(void);
void sub_0005A1E0(void); void script_glue_currency_register(void); int script_writes_decline(GuestRange *, int);
void sub_0005BC20(void); void script_glue_fear_register(void);
void sub_0006ABA0(void); void script_glue_instance_register(void);
void sub_0006B640(void); void script_glue_mag_register(void);
void sub_0005AC00(void); void script_glue_environment_library_open(void);
void sub_0006B0F0(void); void script_glue_landing_library_open(void);
void sub_000F9090(void); void script_glue_gui_part_construct(void);
void sub_000F8FB0(void); void script_glue_gui_part_call(void);
void sub_000F86A0(void); void script_glue_gui_close(void);
void sub_000F8630(void); void script_glue_gui_open(void);
void sub_000D0AB0(void); void script_glue_sound_native(void);
void sub_000E4540(void); void script_glue_graphics_library_open(void);
void sub_00059F50(void); void script_glue_currency_native(void);
void sub_0005A6A0(void); void script_glue_environment_set_param(void);
void sub_0005BA00(void); void script_glue_fear_native(void);
void sub_00061500(void); void script_glue_radar_add_region(void);
void sub_00061620(void); void script_glue_radar_add_tag(void);
void sub_00061720(void); void script_glue_radar_add_group(void);
void sub_00061380(void); void script_glue_radar_remove_region(void);
void sub_00061820(void); void script_glue_radar_library_open(void);
void sub_0005E630(void); void script_glue_hud_scripts_end(void);
void sub_0006ABC0(void); void script_glue_landing_set_zone_marker(void);
void sub_0006AC10(void); void script_glue_landing_set_lock(void);
void sub_0006B4A0(void); void script_glue_mag_native(void);
void sub_00068FE0(void); void script_glue_entry_take_behavior(void);
void sub_00069060(void); void script_glue_entry_take_count(void);
void sub_00069100(void); void script_glue_entry_take_tag(void);
void sub_000692A0(void); void script_glue_entry_take_range(void);
void sub_000693B0(void); void script_glue_entry_take_flags(void);
void sub_000696C0(void); void script_glue_entry_take_type(void);
void sub_00069B70(void); void script_glue_object_event_tell(void);
void sub_00069C30(void); void script_glue_object_destroyed_tell(void);
void sub_0006A130(void); void script_glue_object_listen(void);
void sub_0006DC10(void); void script_glue_objective_init(void);
void sub_000705E0(void); void script_glue_delay_objective_construct(void);
void sub_0006F800(void); void script_glue_region_objective_construct(void);
void sub_0006F650(void); void script_glue_tag_objective_construct(void);
void sub_0006DD60(void); void script_glue_objective_call(void);
void sub_0006F2F0(void); void script_glue_objective_set_mode(void);
void sub_00089360(void); void script_glue_powerup_natives(void);
void sub_0006F500(void); void script_glue_two_test_objective_set(void);
void sub_0006F5E0(void); void script_glue_objective_set_tag(void);
void sub_0006F870(void); void script_glue_region_objective_set(void);
void sub_000DABD0(void); void script_glue_title_told(void);
void sub_000DDA20(void); void script_glue_driver_native(void);
void sub_00069950(void); void script_glue_ranked_records_set(void);
void sub_0006E3A0(void); void script_glue_objective_22b954_construct(void);
void sub_0006F3F0(void); void script_glue_objective_22ba0c_construct(void);
void sub_0006E0A0(void); void script_glue_objective_step_by_script(void);
void sub_000706A0(void); void script_glue_objective_step_by_delay(void);
void sub_0006FE20(void); void script_glue_objective_step_by_gone(void);
void sub_0006FF20(void); void script_glue_objective_step_by_regions(void);
void sub_000707C0(void); void script_glue_objective_start(void);
void sub_000707E0(void); void script_glue_objective_stop(void);
void sub_00070880(void); void script_glue_mission_switch(void);
void sub_00070610(void); void script_glue_delay_objective_set(void);
void sub_00070740(void); void script_glue_mission_push_table(void);
void sub_00070750(void); void script_glue_mission_call(void);
void sub_000FDA50(void); void script_glue_control_part_call(void);
void sub_000FE780(void); void script_glue_screen_call(void);
void sub_000FFC30(void); void script_glue_control_call(void);
void sub_00114B40(void); void script_glue_named_event_tell(void);
void sub_001063E0(void); void script_glue_health_natives_bind(void);
void sub_00070F90(void); void script_glue_mission_remove_region_marker(void);
void sub_00122890(void); void movie_glue_step(void);
void sub_00122950(void); void movie_glue_lua_set_volume(void);
void sub_00122B50(void); void movie_glue_bindings_add(void);
void sub_00122CA0(void); void movie_glue_film_stop(void);
void sub_00122D20(void); void movie_glue_film_pictures_release(void);
void sub_00122760(void); void movie_glue_draw(void); int movie_writes_decline(GuestRange *, int);
void sub_001129F0(void); void movie_glue_lua_cin_is_ready(void);
void sub_00112A60(void); void movie_glue_lua_cin_play(void);
void sub_00112B30(void); void movie_glue_lua_cin_stop(void);
void sub_00112C90(void); void movie_glue_lua_cin_load(void);
void sub_00112D80(void); void movie_glue_cinematic_library_construct(void);
void sub_00111B60(void); void movie_glue_cinematic_callback_push(void);
void sub_00111C40(void); void movie_glue_cinematic_models_loaded(void);
void sub_00112890(void); void movie_glue_cinematic_destroy(void);
void sub_00122D70(void); void movie_glue_film_step(void);
void sub_00122970(void); void movie_glue_stop_from_game(void);
void movie_glue_is_playing(void); void movie_glue_lua_is_playing(void); void movie_glue_full_screen(void); void movie_glue_lua_full_screen(void);
void movie_glue_stop(void); void movie_glue_lua_stop(void);
void sub_00063320(void); void sub_00063510(void); void sub_00063580(void);
void progression_glue_step(void); void progression_glue_event(void); void progression_glue_name(void);
int progression_writes_decline(GuestRange *, int);
void sub_000A0120(void); void targeting_glue_candidate_ok(void); int targeting_writes_candidate_ok(GuestRange *, int);
void sub_000991A0(void); void sub_00097C90(void); void sub_00098050(void); void sub_00099120(void);
void sub_00098110(void); void powers_glue_ability_emitters_post(void);
void sub_0009C380(void); void powers_glue_search_found_creature(void); int powers_writes_decline(GuestRange *, int);
void sub_00097EB0(void); void powers_glue_place_is_ahead(void); int powers_writes_nothing(GuestRange *, int);
void sub_00097C10(void); void powers_glue_ability_show_in_slot(void); int powers_writes_decline(GuestRange *, int);
void sub_00097D20(void); void powers_glue_ability_target_changed(void); int powers_writes_decline(GuestRange *, int);
void sub_00097E60(void); void powers_glue_ability_hold_target(void); int powers_writes_decline(GuestRange *, int);
void sub_00043BD0(void); void powers_glue_object_state_enter(void);
void sub_000A0480(void); void powers_glue_lock_recently_active(void); int powers_writes_lock_recently_active(GuestRange *, int);
void sub_0009EB20(void); void powers_glue_abilities_stop(void);
void sub_0009DE20(void); void powers_glue_ability_slot_set(void);
void sub_0009DF70(void); void powers_glue_abilities_fill_up(void); int powers_writes_abilities_fill_up(GuestRange *, int);
void sub_0009D440(void); void powers_glue_lock_owner_set(void); int powers_writes_lock_owner_set(GuestRange *, int);
void sub_00082310(void); void powers_glue_mover_wanted_heading(void); int powers_writes_mover_wanted_heading(GuestRange *, int);
void sub_00057D20(void); void powers_glue_mover_heading_gap(void);
void sub_0009D230(void); void powers_glue_charged_ability_message(void);
void sub_0009F680(void); void powers_glue_action_clip_finish(void);
void sub_0009F850(void); void powers_glue_action_state_idle(void);
void sub_0009F640(void); void powers_glue_action_clip_start(void);
void sub_0009F300(void); void powers_glue_action_state_enter(void);
void sub_000A2B00(void); void powers_glue_ability_action_change(void);
void sub_000A1FD0(void); void powers_glue_beam_weapon_message(void); int powers_writes_decline(GuestRange *, int);
void sub_00098CE0(void); void powers_glue_camera_weapon_message(void); int powers_writes_decline(GuestRange *, int);
void sub_0009A150(void); void powers_glue_parted_ability_message(void); int powers_writes_decline(GuestRange *, int);
void sub_000A34F0(void); void powers_glue_disguise_step(void); int powers_writes_decline(GuestRange *, int);
void sub_000A3650(void); void powers_glue_disguise_message(void); int powers_writes_decline(GuestRange *, int);
void sub_000A2D70(void); void powers_glue_disguise_button_message(void); int powers_writes_decline(GuestRange *, int);
void sub_000A6F20(void); void powers_glue_weapon_2300c8_message(void); int powers_writes_decline(GuestRange *, int);
void sub_000A54A0(void); void powers_glue_weapon_22fec0_message(void); int powers_writes_decline(GuestRange *, int);
void sub_000A2680(void); void powers_glue_weapon_22fb38_message(void); int powers_writes_decline(GuestRange *, int);
void sub_0004F6B0(void); void sub_0009A6C0(void); void sub_0009A760(void); void sub_00097D70(void);
void sub_0009A420(void); void powers_glue_lock_any_ability_has_target(void); int powers_writes_lock_any_ability_has_target(GuestRange *, int);
void sub_000A19F0(void); void sub_000A1A30(void); void sub_00098FA0(void); void sub_000A3C90(void);
void sub_0009E510(void); void powers_glue_ability_holder_stop(void);
void sub_0009D530(void); void powers_glue_ability_holder_put(void);
void sub_0009DF10(void); void powers_glue_ability_holder_put_named(void); int powers_writes_decline(GuestRange *, int);
void sub_0009D3E0(void); void powers_glue_ability_slot_may_change(void);
void sub_0009D380(void); void powers_glue_ability_holder_refresh(void);
void sub_0009D2D0(void); void powers_glue_slot_rates_take(void); int powers_writes_slot_rates_take(GuestRange *, int);
void sub_000A3710(void); void powers_glue_ability_put_in_slot(void);
void sub_000A7B60(void); void powers_glue_models_ability_put_in_slot(void);
void sub_000A5680(void); void powers_glue_model_ability_put_in_slot(void);
void sub_000A36C0(void); void powers_glue_ability_step_if_in_use(void);
void sub_0009C9E0(void); void powers_glue_later_scan_end(void);
void sub_0009AAE0(void); void powers_glue_stepped_weapon_message(void);
void sub_000A4B10(void); void powers_glue_thought_ability_message(void);
void sub_000A1510(void); void powers_glue_beam_ability_message(void);
void sub_0009C570(void); void powers_glue_later_scan_message(void);
void sub_0009A510(void); void powers_glue_lock_state_idle(void);
void sub_0009A380(void); void powers_glue_lock_ability_use(void);
void sub_0009A2F0(void); void powers_glue_lock_candidate_take(void);
void sub_0009A290(void); void powers_glue_lock_slots_fill(void);
void sub_00098F30(void); void powers_glue_locked_ability_use_on(void);
void sub_00098EE0(void); void powers_glue_locked_ability_target_done(void);
void sub_0009A670(void); void powers_glue_lock_ability_reset(void);
void sub_000A1320(void); void powers_glue_scan_target_handle(void); int powers_writes_scan_target_handle(GuestRange *, int);
void sub_000A3750(void); void powers_glue_creature_ability_target(void);
void sub_000A5800(void); void powers_glue_pk_ability_target(void); int powers_writes_ability_target_found(GuestRange *, int);
void sub_0009A7E0(void); void powers_glue_lock_ability_construct(void);
void sub_000A5F70(void); void powers_glue_pk_table_row(void);
void sub_000A5790(void); void powers_glue_thing_pk_carrier(void);
void sub_000A5740(void); void powers_glue_pk_ask_character(void);
void sub_000A5720(void); void powers_glue_pk_activity_name(void);
void sub_0009A280(void); void powers_glue_lock_mode_count(void);
void sub_0009A270(void); void powers_glue_lock_mode_allows(void); int powers_writes_none(GuestRange *, int);
void powers_glue_state_request(void); void powers_glue_state_tick(void); void powers_glue_begin_target(void);
void movement_glue_jump_request(void); void movement_glue_message(void); void movement_glue_owner_move(void); void movement_glue_thrust_step(void);
void sub_0004F5B0(void); void movement_glue_supply(void);
int movement_writes_decline(GuestRange *, int);
void movement_glue_state_sputter(void); void movement_glue_state_inactive(void);
void movement_glue_state_hit(void); void movement_glue_state_closing(void);
void sub_0004F7D0(void); void movement_glue_state_closed(void);
void sub_0004FFD0(void); void movement_glue_state_opening(void);
void sub_0004FB50(void); void movement_glue_put_away(void);
void sub_0004FBA0(void); void movement_glue_shutdown(void);
void sub_0004FBF0(void); void movement_glue_request_closing(void);
void sub_00051270(void); void movement_glue_owner_update(void);
void sub_00052950(void); void movement_glue_surface_effects_update(void);
void sub_00052DD0(void); void movement_glue_blast_start(void);
void sub_00052D00(void); void movement_glue_blast_below(void);
void sub_00057D50(void); void movement_glue_twist_bones(void); int movement_writes_twist_bones(GuestRange *, int);
void sub_00051680(void); void movement_glue_owner_message(void);
int movement_message_writes_decline(GuestRange *, int);
int movement_owner_writes_decline(GuestRange *, int);
void sub_00050120(void); void movement_glue_state_active(void);
void sub_000503D0(void); void sub_000505E0(void);
int movement_state_writes_decline(GuestRange *, int);
void movement_glue_thrust_band_update(void); int movement_writes_thrust_band_update(GuestRange *, int);
void sub_0004F9E0(void); void sub_0004F800(void); void sub_00054680(void); void sub_0004FC30(void);
void sub_000818B0(void); void movement_glue_character_move(void);
void sub_00050FC0(void); void sub_00054060(void); void sub_00054200(void); void sub_00054590(void);
void sub_00050C50(void); void movement_glue_owner_slow_or_recent(void);
void sub_00050B80(void); void movement_glue_owner_hold_update(void);
void sub_00050A30(void); void movement_glue_movement_choose(void);
void sub_00058750(void); void movement_glue_hold_body_is_supported(void); int movement_writes_hold_body_is_supported(GuestRange *, int);
void sub_00058730(void); void movement_glue_hold_body_before_step(void);
void sub_00058B80(void); void movement_glue_hold_states_step(void);
void sub_00058D20(void); void movement_glue_hold_switch(void);
void sub_00050A80(void); void movement_owner_glue_walking_start_fall(void);
void sub_000510B0(void); void movement_owner_glue_walking_before_step(void);
void sub_00052630(void); void movement_owner_glue_walking_script_call(void);
void sub_00057C10(void); void movement_owner_glue_two_clips_start(void);
void sub_00051BE0(void); void movement_owner_glue_feel_ground(void);
void sub_000537E0(void); void movement_owner_glue_mover_state_14_message(void);
void sub_00053A00(void); void movement_owner_glue_mover_state_15_message(void);
void sub_00053BF0(void); void movement_owner_glue_mover_state_17_message(void);
void sub_000549A0(void); void movement_owner_glue_mover_state_e6_message(void);
void sub_00055050(void); void movement_owner_glue_mover_state_aa_message(void);
void sub_000551D0(void); void movement_owner_glue_mover_state_be_message(void);
void sub_000553F0(void); void movement_owner_glue_mover_state_fa_message(void);
void sub_00055B50(void); void movement_owner_glue_mover_state_fe_message(void);
void sub_00057220(void); void movement_owner_glue_mover_state_1e_message(void);
void sub_00057F90(void); void movement_owner_glue_walking_turn_step(void);
void sub_000585A0(void); void movement_owner_glue_bone_fasten(void);
void sub_000588C0(void); void movement_owner_glue_hold_hear(void);
void sub_00058A80(void); void movement_glue_hold_after_step(void);
void sub_000586B0(void); void movement_glue_hold_place_body(void);
void sub_0004EE40(void); void movement_glue_companion_follow(void);
void sub_0008E4E0(void); void movement_glue_hover_engine_sound(void);
void sub_0008E650(void); void movement_glue_hover_update(void); int movement_owner_writes_decline(GuestRange *, int);
void sub_0008DF20(void); void movement_glue_hover_steer(void); int movement_owner_writes_decline(GuestRange *, int);
void sub_00082250(void); void movement_glue_mover_velocity(void); int movement_writes_mover_velocity(GuestRange *, int);
void sub_00082270(void); void movement_glue_mover_set_velocity(void);
void sub_000822B0(void); void movement_glue_mover_set_input(void);
void sub_00054B00(void); void movement_glue_mover_body(void); int movement_writes_mover_body(GuestRange *, int);
void sub_00052070(void); void movement_glue_owner_set_velocity(void);
void sub_00012130(void); void movement_glue_body_owner_velocity(void); int movement_writes_body_owner_velocity(GuestRange *, int);
void sub_0008E320(void); void movement_glue_mover_measure_ground_speed(void); int movement_writes_mover_measure_ground_speed(GuestRange *, int);
void movement_glue_owner_horiz_speed(void); void movement_glue_owner_steer(void); void movement_glue_owner_apply(void); void movement_glue_owner_lift(void);
void sub_0004F5C0(void);
void sub_00094180(void); void sub_00094A90(void); void sub_00094170(void); void sub_00094AE0(void);
void sub_00094270(void); void emitters_glue_post_now_if_any(void);
void sub_000943E0(void); void emitters_glue_names_post(void); int emitters_writes_decline(GuestRange *, int);
void emitters_glue_update_one(void); void emitters_glue_update(void); void emitters_glue_arm_one(void); void emitters_glue_arm(void);
void sub_00121AE0(void); void emitters_glue_particles_start_at_point(void); int emitters_writes_particles_start(GuestRange *, int);
void sub_00121860(void); void emitters_glue_particles_start_on_ring(void);
void sub_0011F100(void); void emitters_glue_particle_stream_count(void); int emitters_writes_particle_stream_count(GuestRange *, int);
void sub_0011F220(void); void emitters_glue_effect_stream_step(void);
void sub_0011F310(void); void emitters_glue_effect_stream_end_owned(void);
void sub_0011F4C0(void); void emitters_glue_effect_stream_advance(void);
void sub_00120120(void); void emitters_glue_bone_emitter_construct(void); int emitters_writes_bone_emitter_construct(GuestRange *, int);
void sub_00120180(void); void emitters_glue_bone_emitter_reset(void); int emitters_writes_bone_emitter_reset(GuestRange *, int);
void sub_001201C0(void); void emitters_glue_bone_emitter_place(void); int emitters_writes_bone_emitter_place(GuestRange *, int);
void sub_0011AEC0(void); void emitters_glue_played_effect_take_place(void); int emitters_writes_played_effect_take_place(GuestRange *, int);
void sub_0011B090(void); void emitters_glue_played_effect_step(void);
void sub_001202D0(void); void emitters_glue_bone_emitter_start(void);
void sub_00121D70(void); void emitters_glue_grid_things_moved(void);
void sub_0011FA30(void); void emitters_glue_quad_particles_step(void); int emitters_writes_quad_particles_step(GuestRange *, int);
void sub_0011E8E0(void); void emitters_glue_solid_particles_step(void); int emitters_writes_solid_particles_step(GuestRange *, int);
void sub_0011E590(void); void emitters_glue_solid_particles_make(void); int emitters_writes_solid_particles_make(GuestRange *, int);
void sub_0011EDC0(void); void emitters_glue_effect_stream_construct(void); int emitters_writes_effect_stream_construct(GuestRange *, int);
void sub_0011EEC0(void); void emitters_glue_effect_stream_start(void);
void sub_0011F5E0(void); void emitters_glue_quad_particles_make(void); int emitters_writes_quad_particles_make(GuestRange *, int);
void sub_0011F040(void); void emitters_glue_effect_stream_make(void); int emitters_writes_decline(GuestRange *, int);
void sub_0011F3F0(void); void emitters_glue_effect_stream_flags_set(void);
int emitters_writes_update_one(GuestRange *, int); int emitters_writes_update(GuestRange *, int); int emitters_writes_arm_one(GuestRange *, int); int emitters_writes_arm(GuestRange *, int);
void sub_00028220(void); void sub_0004F470(void); void sub_0004F4C0(void);
void anim_channels_glue_progress(void); void anim_channels_glue_clip_duration(void); void anim_channels_glue_set_rate(void);
int anim_channels_writes_none(GuestRange *, int); int anim_channels_writes_set_rate(GuestRange *, int);
void sub_001095C0(void); void attach_glue_follow_node(void); int attach_writes_follow_node(GuestRange *, int);
void sub_000A2B70(void); void attach_glue_follow_plainly(void);
void sub_00086150(void); void attach_glue_follow_with_body(void);
void sub_000954D0(void); void resources_glue_find_c1927c00(void); int resources_writes_none(GuestRange *, int);
void sub_00097B00(void); void resources_glue_tuning_resource_find(void);
void sub_000975A0(void); void resources_glue_resource_holder_construct(void); int resources_writes_resource_holder_construct(GuestRange *, int);
void sub_000970C0(void); void resources_glue_named_lists_reset(void); int resources_writes_named_lists_reset(GuestRange *, int);
void sub_000AE990(void); void resources_glue_paper_material_drop(void); int resources_writes_decline(GuestRange *, int);
void sub_000AE980(void); void resources_glue_paper_material_get(void); int resources_writes_decline(GuestRange *, int);
void sub_000ADF60(void); void resources_glue_leaf_material_drop(void); int resources_writes_decline(GuestRange *, int);
void sub_000ADF50(void); void resources_glue_leaf_material_get(void); int resources_writes_decline(GuestRange *, int);
void sub_000AD3D0(void); void resources_glue_flower_material_drop(void); int resources_writes_decline(GuestRange *, int);
void sub_000AD3C0(void); void resources_glue_flower_material_get(void); int resources_writes_decline(GuestRange *, int);
void sub_000ABE80(void); void resources_glue_dust_material_drop(void); int resources_writes_decline(GuestRange *, int);
void sub_000ABE70(void); void resources_glue_dust_material_get(void); int resources_writes_decline(GuestRange *, int);
void sub_000AB5F0(void); void resources_glue_butterfly_material_drop(void); int resources_writes_decline(GuestRange *, int);
void sub_000AB5E0(void); void resources_glue_butterfly_material_get(void); int resources_writes_decline(GuestRange *, int);
void sub_000D1870(void); void resources_glue_find_1520e7af(void);
void sub_00110570(void); void resources_glue_id_table_lookup(void);
void sub_000679C0(void); void resources_glue_spawner_types_any_counted(void);
void sub_001105F0(void); void resources_glue_find_resource_of_four_types(void);
void sub_00069590(void); void resources_glue_spawner_due(void); int resources_writes_spawner_due(GuestRange *, int);
void sub_000AF860(void); void resources_glue_numbered_resource_next(void); int resources_writes_numbered_resource_next(GuestRange *, int);
void sub_000DE840(void); void resources_glue_touch(void); int resources_writes_decline(GuestRange *, int);
void sub_000DE580(void); void resources_glue_cache_blocks_unpack(void);
void sub_000DE040(void); void resources_glue_cache_make_room(void);
void sub_000DDE30(void); void resources_glue_cache_construct(void); int resources_writes_cache_construct(GuestRange *, int);
void sub_000DDD00(void); void resources_glue_cache_block_drop(void);
void sub_000DB1A0(void); void resources_glue_data_for(void);
void sub_000DCDE0(void); void resources_glue_file_read_ended(void);
void sub_000DCC10(void); void resources_glue_file_step(void);
void sub_000DBF40(void); void resources_glue_file_open(void);
void sub_000DBEE0(void); void resources_glue_file_close(void);
void sub_000DE1E0(void); void resources_glue_cache_read_block(void);
void sub_000DDFC0(void); void resources_glue_cache_throw_out_all(void);
void sub_0019FDD0(void); void resources_glue_touch_current(void); int resources_writes_touch_current(GuestRange *, int);
void sub_000B9CB0(void); void memory_glue_shared_string_free(void); int memory_writes_shared_string_free(GuestRange *, int);
void sub_000B9CD0(void); void memory_glue_shared_string_new(void); int memory_writes_shared_string_new(GuestRange *, int);
void sub_000B9C70(void); void memory_glue_string_duplicate(void); int memory_writes_string_duplicate(GuestRange *, int);
void sub_000BCA80(void); void memory_glue_scratch_array_construct(void); int memory_writes_scratch_array_construct(GuestRange *, int);
void sub_000BCCE0(void); void memory_glue_scratch16_array_construct(void); int memory_writes_scratch16_array_construct(GuestRange *, int);
void sub_000BCBB0(void); void memory_glue_scratch4_second_array_construct(void);
void sub_000BA9E0(void); void memory_glue_scratch4_array_construct(void); int memory_writes_scratch4_array_construct(GuestRange *, int);
void sub_000BCB10(void); void memory_glue_scratch_array_destroy(void); int memory_writes_scratch_array_destroy(GuestRange *, int);
void sub_000BCD70(void); void memory_glue_scratch16_array_destroy(void); int memory_writes_scratch16_array_destroy(GuestRange *, int);
void sub_000BCC40(void); void memory_glue_scratch4_second_array_destroy(void);
void sub_000BAA70(void); void memory_glue_scratch4_array_destroy(void); int memory_writes_scratch4_array_destroy(GuestRange *, int);
void sub_000C49E0(void); void memory_glue_scratch48_array_construct(void); int memory_writes_scratch48_array_construct(GuestRange *, int);
void sub_000C4A80(void); void memory_glue_scratch48_array_destroy(void); int memory_writes_scratch48_array_destroy(GuestRange *, int);
void sub_001298F0(void); void memory_glue_hit_collector_destroy(void); int memory_writes_hit_collector_destroy(GuestRange *, int);
void sub_000BCE10(void); void memory_glue_collector_take_pair(void); int memory_writes_collector_take_pair(GuestRange *, int);
void sub_000BCFC0(void); void memory_glue_pair_collector_destroy(void); int memory_writes_pair_collector_destroy(GuestRange *, int);
void sub_0010D950(void); void memory_glue_vertex_data_release(void); int memory_writes_vertex_data_release(GuestRange *, int);
void sub_000668C0(void); void memory_glue_vertex_nodes_erase(void); int memory_writes_vertex_nodes_erase(GuestRange *, int);
void sub_00186FE0(void); void memory_glue_named_object_destroy(void); int memory_writes_named_object_destroy(GuestRange *, int);
void sub_00181500(void); void memory_glue_manager_release(void); int memory_writes_manager_release(GuestRange *, int);
void sub_00181540(void); void memory_glue_manager_release_sized(void);
void sub_000B8D00(void); void memory_glue_memory_manager_set(void); int memory_writes_memory_manager_set(GuestRange *, int);
void sub_0004EC10(void); void memory_glue_vertex_base_delete(void); int memory_writes_vertex_base_delete(GuestRange *, int);
void sub_0004ED20(void); void memory_glue_vertex_object_destroy(void); int memory_writes_vertex_object_destroy(GuestRange *, int);
void sub_000AB340(void); void memory_glue_vertex_object_second_delete(void);
void sub_000666E0(void); void memory_glue_vertex_object_delete(void); int memory_writes_vertex_object_delete(GuestRange *, int);
void sub_000F2990(void); void memory_glue_block_pair_free(void); int memory_writes_block_pair_free(GuestRange *, int);
void sub_00095C60(void); void memory_glue_owned_blocks_erase(void); int memory_writes_owned_blocks_erase(GuestRange *, int);
void sub_00097730(void); void memory_glue_strike_pairs_step(void); int memory_writes_decline(GuestRange *, int);
void sub_00096700(void); void memory_glue_event_listener_remove(void); int memory_writes_decline(GuestRange *, int);
void sub_000956B0(void); void memory_glue_listener_queue_of(void);
void sub_00096570(void); void memory_glue_listener_queues_delete(void); int memory_writes_decline(GuestRange *, int);
void sub_00096330(void); void memory_glue_event_queue_set_closed(void); int memory_writes_decline(GuestRange *, int);
void sub_000962D0(void); void memory_glue_event_queue_for_listeners(void); int memory_writes_decline(GuestRange *, int);
void sub_00096200(void); void memory_glue_event_queues_deliver(void); int memory_writes_decline(GuestRange *, int);
void sub_000961A0(void); void memory_glue_event_listener_add(void); int memory_writes_decline(GuestRange *, int);
void sub_00097800(void); void memory_glue_owned_blocks_destroy(void); int memory_writes_owned_blocks_destroy(GuestRange *, int);
void sub_000E6B90(void); void memory_glue_resource_parts_unload(void); int memory_writes_resource_parts_unload(GuestRange *, int);
void sub_000E6E10(void); void memory_glue_resource_parts_unload_base(void); int memory_writes_resource_parts_unload_base(GuestRange *, int);
void sub_000E6D90(void); void memory_glue_resource_unload(void); int memory_writes_resource_unload(GuestRange *, int);
void sub_0006FCB0(void); void memory_glue_class_22b894_delete(void); int memory_writes_vtable_only_delete(GuestRange *, int);
void sub_000D9A70(void); void memory_glue_class_23389c_delete(void); int memory_writes_class_23389c_delete(GuestRange *, int);
void sub_000DE820(void); void memory_glue_six_lists_delete(void); int memory_writes_six_lists_delete(GuestRange *, int);
void sub_00181580(void); void memory_glue_class_23d78c_delete(void);
void sub_000BBA10(void); void memory_glue_one_word_object_delete(void);
void sub_000BBCE0(void); void memory_glue_two_part_object_delete(void); int memory_writes_two_part_object_delete(GuestRange *, int);
void sub_000BB940(void); void memory_glue_physics_base_delete(void); int memory_writes_physics_one_word_delete(GuestRange *, int);
void sub_00070D80(void); void memory_glue_class_22bb38_delete(void); int memory_writes_class_22bb38_delete(GuestRange *, int);
void sub_000D2860(void); void memory_glue_class_233428_delete(void); int memory_writes_class_233428_delete(GuestRange *, int);
void sub_001A2C80(void); void memory_glue_class_2400a4_delete(void);
void sub_00079D40(void); void memory_glue_dword_array_destroy(void); int memory_writes_array_destroy(GuestRange *, int);
void sub_0009E610(void); void memory_glue_record20_array_destroy(void); int memory_writes_record20_array_destroy(GuestRange *, int);
void sub_000373A0(void); void memory_glue_owned_dword_array_destroy(void); int memory_writes_owned_dword_array_destroy(GuestRange *, int);
void sub_001A0000(void); void memory_glue_class_23ffa0_destroy(void); int memory_writes_class_23ffa0_destroy(GuestRange *, int);
void sub_0003A5B0(void); void memory_glue_class_228a70_destroy(void); int memory_writes_class_228a70_destroy(GuestRange *, int);
void sub_00037180(void); void memory_glue_class_2289fc_destroy(void); int memory_writes_class_2289fc_destroy(GuestRange *, int);
void sub_0002EA20(void); void memory_glue_hash_table24_construct(void); int memory_writes_hash_table24_construct(GuestRange *, int);
void sub_0002FFF0(void); void memory_glue_near_entries_refresh(void);
void sub_00039320(void); void memory_glue_word_vector_object_copy(void);
void sub_0003A5F0(void); void memory_glue_word_vector_object_from_vector(void);
void sub_000CC390(void); void memory_glue_three_arrays_destroy(void); int memory_writes_three_arrays_destroy(GuestRange *, int);
void sub_000FBA40(void); void memory_glue_four_parts_destroy(void);
void sub_000CC0D0(void); void memory_glue_three_arrays_construct(void); int memory_writes_three_arrays_construct(GuestRange *, int);
void sub_000CC700(void); void memory_glue_animator_construct(void); int memory_writes_animator_construct(GuestRange *, int);
void sub_00095250(void); void memory_glue_dword3_array_destroy(void);
void sub_000BA420(void); void small_glue_body_saved_motion(void);
void sub_0012C610(void); void small_glue_wrapped_body_is_fixed(void);
void sub_001250C0(void); void small_glue_body_pair_push(void);
void sub_00124F40(void); void small_glue_body_pair_set_in_world(void);
void sub_0011C760(void); void small_glue_start_noted_as_base(void);
void sub_00124AE0(void); void small_glue_body_pair_set_owner_and_layer(void);
void sub_00124910(void); void small_glue_body_pair_set_free(void);
void sub_00124930(void); void small_glue_body_pair_is_free(void);
void sub_001355F0(void); void small_glue_led_proxy_body_is_free(void);
void sub_0012AB50(void); void small_glue_body_set_collision_group(void); int small_writes_decline(GuestRange *, int);
void sub_0012AB10(void); void small_glue_body_set_layer(void);
void sub_00132530(void); void small_glue_body_create_with_own_shape(void);
void sub_000B9250(void); void small_glue_class_count_members(void);
void sub_000B9210(void); void small_glue_class_member_at(void);
void sub_000B92A0(void); void small_glue_class_object_act(void);
void sub_000B9280(void); void small_glue_class_object_answer(void);
void sub_000B94D0(void); void small_glue_class_find_pointers(void);
void sub_001198C0(void); void small_glue_base_take_message(void);
void sub_0012C5F0(void); void small_glue_wrapped_body_is_keyframed(void);
void sub_000112F0(void); void abilities_glue_behaviour_value(void);
void sub_0010DFE0(void); void attach_glue_attachments_set_shown(void); int attach_writes_attachments_set_shown(GuestRange *, int);
void sub_0010DFA0(void); void attach_glue_attachments_set_switch(void); int attach_writes_decline(GuestRange *, int);
void sub_0010E020(void); void attach_glue_attachment_remove(void);
void sub_0010EAB0(void); void attach_glue_forward_set_switch(void);
void sub_0010EAC0(void); void attach_glue_forward_set_shown(void); int attach_writes_forward_set_shown(GuestRange *, int);
void sub_0010EAD0(void); void attach_glue_forward_method_0x08(void);
void sub_00107F70(void); void attach_glue_fixed_to_bone_place(void); int attach_writes_fixed_to_bone_place(GuestRange *, int);
void sub_0010DEC0(void); void attach_glue_node_assign(void); int attach_writes_node_assign(GuestRange *, int);
void sub_00109710(void); void attach_glue_prop_set_shown(void); int attach_writes_prop_set_shown(GuestRange *, int);
void sub_00081790(void); void attach_glue_actor_set_shown(void); int attach_writes_actor_set_shown(GuestRange *, int);
void sub_0010E1B0(void); void attach_glue_attachment_hang(void);
void sub_0010A300(void); void attach_glue_hung_objects_delete(void);
void sub_0010E110(void); void attach_glue_attachments_message(void);
void sub_00081760(void); void attach_glue_attachment_show(void);
void sub_0010E0C0(void); void attach_glue_attachments_follow(void); int attach_writes_decline(GuestRange *, int);
void sub_0010E080(void); void attach_glue_attachments_clear(void); int attach_writes_attachments_clear(GuestRange *, int);
void sub_00050300(void); void sub_000504E0(void);
void powers_glue_end_target(void); void powers_glue_drop_lock(void); void powers_glue_lock_try_begin(void);
void powers_glue_lock_end(void); void powers_glue_scan_goto(void); void powers_glue_scan_counter(void);
void powers_glue_scan_finish(void); void powers_glue_scan_end(void); void powers_glue_scan_try_begin(void);
int powers_writes_state_request(GuestRange *, int); int powers_writes_decline(GuestRange *, int);
void sub_000A0AB0(void); void lockon_glue_update(void);
void sub_0009FFF0(void); void sub_0009FF70(void); void sub_0009FED0(void);
void lockon_glue_set_mode(void); void lockon_glue_select(void); void lockon_glue_clear(void);
int lockon_writes_decline(GuestRange *, int);
void sub_000A04E0(void); void targeting_glue_candidates_sort(void); int targeting_writes_candidates_sort(GuestRange *, int);
void sub_001101D0(void); void targeting_glue_target_within_range(void); int targeting_writes_none(GuestRange *, int);
void sub_001104A0(void); void targeting_glue_targets_gather(void); int targeting_writes_targets_gather(GuestRange *, int);
void sub_00096CF0(void); void sounds_glue_pick_unplayed(void); int sounds_writes_pick_unplayed(GuestRange *, int);
void sub_000D1790(void); void sounds_glue_cue_spread_sample(void); void sub_000D17C0(void); void sounds_glue_cue_floor_blend_sample(void); int sounds_writes_cue_sample(GuestRange *, int);
void sub_000D3FC0(void); void sounds_glue_repeating_sound_update(void); int sounds_writes_repeating_sound_update(GuestRange *, int);
void sub_000CFF20(void); void sounds_glue_distance_fade(void); int sounds_writes_distance_fade(GuestRange *, int);
void sub_000D3730(void); void sounds_glue_sound_zones_update(void); int sounds_writes_decline(GuestRange *, int);
void sub_00107C00(void); void sounds_glue_object_cue_play_once(void);
void sub_00107CC0(void); void sounds_glue_object_cue_start(void);
void sub_00107C40(void); void sounds_glue_cue_play_from(void); int sounds_writes_cue_play_from(GuestRange *, int);
void sub_000D1890(void); void sounds_glue_cue_play_at(void); int sounds_writes_cue_play_at(GuestRange *, int);
void sub_00113E60(void); void sounds_glue_music_play_cue(void);
void sub_00108360(void); void sounds_glue_has_cue_for(void); int sounds_writes_has_cue_for(GuestRange *, int);
void sub_00108960(void); void sounds_glue_cues_play_all(void);
void sub_001089F0(void); void sounds_glue_cue_play_first(void);
void sub_000D17F0(void); void sounds_glue_cue_pick(void); int sounds_writes_cue_pick(GuestRange *, int);
void sub_00097200(void); void sounds_glue_thought_lookup(void); int sounds_writes_thought_lookup(GuestRange *, int);
void sub_00097400(void); void sounds_glue_script_thoughts(void); int sounds_writes_decline(GuestRange *, int);
int movie_writes_none(GuestRange *, int); int movie_writes_decline(GuestRange *, int); int movie_writes_lua_push(GuestRange *, int);
void sub_00092C90(void); void sub_000A8260(void);
void weapons_glue_weapon_message(void); int weapons_writes_weapon_message(GuestRange *, int); void sub_00093260(void); void sub_000932C0(void);
void vecmath_glue_vec4_mul_in_place(void); int vecmath_writes_ecx_vec4(GuestRange *, int);
void vecmath_glue_vec4_dot_wzyx(void); int vecmath_writes_none(GuestRange *, int);
void vecmath_glue_mat_map_point2(void); int vecmath_writes_arg0_vec2(GuestRange *, int);
void vecmath_glue_mat_map_point2_in_place(void); int vecmath_writes_edx_vec2(GuestRange *, int);
void weapons_glue_spin_angles_advance(void); int weapons_writes_spin_angles(GuestRange *, int);
void weapons_glue_anim_cursors_reset(void); int weapons_writes_anim_cursors(GuestRange *, int);
void weapons_glue_record37_copy(void); int weapons_writes_record37(GuestRange *, int);
void sub_00106A00(void);
void sub_00106A80(void);
void health_glue_character_change(void);
void health_glue_character_set_fraction(void);
int health_writes_character_change(GuestRange *, int);
int health_writes_character_set_fraction(GuestRange *, int);
void sub_000DA3A0(void);
void memory_glue_heap_grow(void);
int memory_writes_heap_grow(GuestRange *, int);
void sub_000DA220(void);
void memory_glue_heap_merge(void);
int memory_writes_heap_merge(GuestRange *, int);
void sub_000D81B0(void);
void sub_000DBA60(void); void globals_glue_context_take_pages(void); int globals_writes_context_take_pages(GuestRange *, int);
void sub_000DBAD0(void); void globals_glue_source_take_pages(void);
void sub_000DBB80(void); void globals_glue_block_move_to_other_end(void);
void sub_000DBC20(void); void globals_glue_loaded_block_place(void);
void sub_000DC830(void); void globals_glue_source_block_read(void);
void sub_000DC780(void); void globals_glue_source_block_open(void);
void sub_000DC160(void); void globals_glue_source_set_up(void);
void globals_glue_context_take(void);
int globals_writes_context_range(GuestRange *, int);
void sub_000DA2E0(void);
void memory_glue_heap_init(void);
int memory_writes_heap_init(GuestRange *, int);
void sub_000DC6B0(void);
void sub_000DB500(void);
void sub_0010F010(void);
void resources_glue_find(void);
void resources_glue_manager_find(void);
void sub_000DB1E0(void); void resources_glue_manager_find_first(void);
void resources_glue_damage_multiplier(void);
int resources_writes_arg_slots(GuestRange *, int);
void health_glue_change(void);
void sub_000122F0(void); void health_glue_set_clamped(void); int health_writes_pool_and_arg(GuestRange *, int);
void sub_000122E0(void); void health_glue_character_set_health(void); int health_writes_character_set_health(GuestRange *, int);
void sub_000120B0(void); void health_glue_damage_health_is_empty(void); int small_writes_none(GuestRange *, int);
void sub_0008C3B0(void); void health_glue_damage_type_flag_while_alive(void); int small_writes_none(GuestRange *, int);
void sub_0008C160(void); void health_glue_damage_type_exempts(void); int small_writes_none(GuestRange *, int);
void sub_0010E9E0(void); void health_glue_pool_from_range(void); int health_writes_pool_from_range(GuestRange *, int);
void sub_00085750(void); void health_glue_state_until_spent(void); int health_writes_decline(GuestRange *, int);
void sub_00085710(void); void health_glue_states_message(void);
void sub_000857F0(void); void health_glue_mending_update(void);
void sub_00086250(void); void health_glue_player_health_bar_reset(void);
void sub_00085A60(void); void health_glue_player_health_mend(void);
void sub_00085720(void); void health_glue_player_health_hit(void);
void sub_00085E90(void); void health_glue_mending_leave(void);
void sub_00085FE0(void); void health_glue_mending_enter(void);
void sub_00011270(void); void health_glue_character_do_away(void);
void sub_000427D0(void); void health_glue_damage_model_dismantle(void);
void sub_00043270(void); void health_glue_building_destroy(void);
void sub_000439A0(void); void health_glue_building_effects_sound(void);
void sub_00044A10(void); void health_glue_building_restore(void);
void sub_00048FD0(void); void health_glue_buildings_set(void);
void sub_00049320(void); void health_glue_buildings_keep_function(void);
void sub_00049CE0(void); void health_glue_buildings_step(void);
void sub_0004AFE0(void); void health_glue_building_effect_release(void);
void sub_00043640(void); void health_glue_building_body_set(void);
void sub_0004ADC0(void); void health_glue_effect_body_make(void);
void sub_0004B740(void); void health_glue_blast_body_make(void);
void sub_00042C70(void); void health_glue_damage_model_states(void); int health_writes_only_reads(GuestRange *, int);
void sub_000433B0(void); void health_glue_health_ratio(void);
int health_writes_pool(GuestRange *, int);
int objects_writes_pool_entry(GuestRange *, int);
int objects_writes_entry_pool_add(GuestRange *, int);
int containers_writes_make_room(GuestRange *, int);
void sub_00109FA0(void); void containers_glue_list_ac_remove(void); int containers_writes_list_ac_remove(GuestRange *, int);
void sub_0010A260(void); void containers_glue_list_ac_append(void); int containers_writes_list_ac_append(GuestRange *, int);
void sub_0010C650(void); void containers_glue_array28_insert(void); int containers_writes_array28_insert(GuestRange *, int);
void sub_00110360(void); void containers_glue_dword_array_append(void); int containers_writes_dword_array_append(GuestRange *, int);
int objects_writes_item_register(GuestRange *, int);
int vecmath_writes_ecx_vec4(GuestRange *, int);
int matrix_writes_mat3x4(GuestRange *, int);
void objects_glue_byte_5c(void);
void objects_glue_record38_copy(void);
void objects_glue_construct_e2300(void);
void containers_glue_value_list_erase_range(void);
int objects_writes_ecx_38(GuestRange *, int);
int objects_writes_construct_e2300(GuestRange *, int);
int containers_writes_value_list_erase_range(GuestRange *, int);
int containers_writes_erase_133f50(GuestRange *, int);
int containers_writes_arg0_dword(GuestRange *, int);
int containers_writes_node_list_erase(GuestRange *, int);
int objects_writes_spring(GuestRange *, int);
void matrix_glue_inverse_rigid(void);
void matrix_glue_vec4_normalize_fast(void);
void containers_glue_slot_table_release(void);
void objects_glue_record_70_field_4(void);
void objects_glue_linked_flag_2c(void);
void objects_glue_lua_is_nil(void);
void objects_glue_lua_is_none(void);
void objects_glue_lua_is_table(void);
void objects_glue_lua_is_string(void);
void objects_glue_lua_unref(void);
int matrix_writes_vec4(GuestRange *, int);
int containers_writes_slot_table(GuestRange *, int);
void containers_glue_slot_pool_release(void);
int containers_writes_slot_pool_release(GuestRange *, int);
void containers_glue_slot_pool_take(void);
int containers_writes_slot_pool_take(GuestRange *, int);
void containers_glue_slot_pool_acquire(void);
int containers_writes_slot_pool_acquire(GuestRange *, int);
void containers_glue_slot_object_destroy(void);
int containers_writes_slot_object_destroy(GuestRange *, int);
void containers_glue_slot_object_construct(void);
void sub_00114AD0(void); void containers_glue_construct_2363d0(void); int containers_writes_construct_2363d0(GuestRange *, int);
void sub_00070DB0(void); void containers_glue_construct_object_248a10(void); int containers_writes_construct_object_248a10(GuestRange *, int);
void sub_00070DD0(void); void containers_glue_destroy_object_248a10(void);
int containers_writes_slot_object_construct(GuestRange *, int);
int objects_writes_lua_unref(GuestRange *, int);
void vecmath_glue_angle_difference(void);
void vecmath_glue_fmod(void);
void vecmath_glue_quat_multiply(void);
void sub_001917E0(void); void containers_glue_list_node_init(void); int containers_writes_list_node_init(GuestRange *, int);
void containers_glue_list_add_unique(void);
void containers_glue_list_remove(void);
void sub_00065F80(void); void containers_glue_listed_object_delete(void); int containers_writes_listed_object_delete(GuestRange *, int);
void sub_00065FC0(void); void memory_glue_class_22ae2c_init(void); int memory_writes_class_22ae2c_init(GuestRange *, int);
void containers_glue_pair_array_find(void);
void containers_glue_erase_111bd0(void);
void containers_glue_erase_11c50(void);
int containers_writes_erase_111bd0(GuestRange *, int);
int containers_writes_erase_11c50(GuestRange *, int);
int containers_writes_list_add(GuestRange *, int);
int containers_writes_list_remove(GuestRange *, int);
int containers_writes_pair_array(GuestRange *, int);
void objects_glue_context_push(void);
void objects_glue_context_pop(void);
void objects_glue_global_249ae4(void);
void objects_glue_global_286884_field_0(void);
void objects_glue_global_286884_field_c(void);
void objects_glue_clock_milliseconds(void);
void objects_glue_attached_byte_29(void);
void objects_glue_field_130_48(void);
void objects_glue_fields_30_34_equal(void);
void objects_glue_find_in_table_2c04(void);
void objects_glue_set_74_78(void);
void objects_glue_flags_46_update(void);
void objects_glue_set_kind3_vector(void);
void objects_glue_mark_up_tree(void);
void objects_glue_construct_232a14(void);
void objects_glue_set_vtable_228a60(void);
void objects_glue_construct_230f20(void);
void objects_glue_nothing_1arg(void);
void objects_glue_message_55cf0(void);
int objects_writes_74_78(GuestRange *, int);
int objects_writes_arg0_byte(GuestRange *, int);
void sub_0012CFE0(void); void objects_glue_source_vector_or_default(void); int objects_writes_vec3_arg0(GuestRange *, int);
int objects_writes_context(GuestRange *, int);
int objects_writes_ecx_16(GuestRange *, int);
int objects_writes_ecx_4(GuestRange *, int);
int objects_writes_ecx_8(GuestRange *, int);
int objects_writes_flags_46(GuestRange *, int);
int objects_writes_kind3_vector(GuestRange *, int);
int objects_writes_mark_up_tree(GuestRange *, int);
int objects_writes_message_55cf0(GuestRange *, int);
int objects_writes_none(GuestRange *, int);
void vecmath_glue_ceil(void);
void vecmath_glue_floor(void);
void vecmath_glue_acos_clamped(void);
void vecmath_glue_build_trig_tables(void);
void small_glue_global_285da4(void);
void objects_glue_context_current(void);
void small_glue_set_first_to_one(void);
void small_glue_set_value(void);
void small_glue_construct_229c38(void);
void memstr_glue_str_copy_bounded(void);
int vecmath_writes_trig_tables(GuestRange *, int);
int small_writes_ecx_4(GuestRange *, int);
int small_writes_ecx_8(GuestRange *, int);
void sub_00050940(void); void small_glue_input_message_init(void); int small_writes_input_message(GuestRange *, int);
int small_writes_value_slot(GuestRange *, int);
void vecmath_glue_acos(void);
void vecmath_glue_asin(void);
void sub_0007B770(void); void vecmath_glue_held_angle(void);
void vecmath_glue_vec2_angle(void);
void vecmath_glue_tan(void);
void vecmath_glue_vec2_length(void);
void vecmath_glue_vec3_distance(void);
void vecmath_glue_vec2_normalize(void);
void vecmath_glue_quat_normalize(void);
void vecmath_glue_mat4_transpose(void);
void matrix_glue_transform_direction(void);
void matrix_glue_transform_point(void);
void matrix_glue_quat_to_mat4(void);
void sub_000D5FD0(void); void matrix_glue_from_quat_scale_pos(void);
void sub_0011A920(void); void matrix_glue_world_matrix_refresh(void); int matrix_writes_world_matrix_refresh(GuestRange *, int);
void matrix_glue_rotate_by_quat(void);
void matrix_glue_multiply_transposed(void);
int matrix_writes_vec3(GuestRange *, int);
int matrix_writes_mat4(GuestRange *, int);
void vecmath_glue_vec4_add_scaled(void);
void vecmath_glue_vec2_lerp(void);
void vecmath_glue_vec3_lerp(void);
void vecmath_glue_vec4_lerp(void);
void vecmath_glue_vec2_length_sq(void);
void vecmath_glue_vec3_cross(void);
void vecmath_glue_vec3_min(void);
void vecmath_glue_vec3_max(void);
void vecmath_glue_vec3_clamp(void);
void vecmath_glue_mat4_set_identity(void);
void sub_000D52F0(void); void memstr_glue_str_find_char(void);
void sub_00035010(void); void geometry_glue_angle_owner_set_wrapped(void); int geometry_writes_angle_owner_set_wrapped(GuestRange *, int);
void sub_00135A10(void); void objects_glue_has_tracker_position(void); int objects_writes_arg0_vec3_position(GuestRange *, int);
void sub_0012D050(void); void objects_glue_tracker_vector_40(void);
void sub_0012D1B0(void); void objects_glue_tracker_vector_50(void);
void sub_000C0820(void); void classes_glue_init_with_two_zero_rows(void); int classes_writes_init_with_two_zero_rows(GuestRange *, int);
void sub_00184260(void); void classes_glue_init_with_identity_rows(void); int classes_writes_init_with_identity_rows(GuestRange *, int);
void sub_0004C280(void); void geometry_glue_angle_minus_base(void);
void sub_00020950(void); void classes_glue_construct_2275fc(void);
void sub_00029990(void); void classes_glue_construct_22803c(void);
void sub_000206E0(void); void classes_glue_construct_2274b4(void);
void sub_0001CA70(void); void classes_glue_construct_227044(void);
void sub_0001D180(void); void classes_glue_construct_2271c0(void);
void sub_0001D740(void); void classes_glue_construct_227268(void);
void sub_000213D0(void); void classes_glue_construct_2276ec(void);
void sub_00021B10(void); void classes_glue_construct_227788(void);
void sub_00021BB0(void); void classes_glue_construct_2277d4(void);
void sub_00021EE0(void); void classes_glue_construct_22786c(void);
void sub_000260E0(void); void classes_glue_construct_227af8(void);
void sub_00026920(void); void classes_glue_construct_227be8(void);
void sub_00026F50(void); void classes_glue_construct_227ce8(void);
void sub_00027A40(void); void classes_glue_construct_227d38(void);
void sub_00028B80(void); void classes_glue_construct_227e98(void);
void sub_00028BF0(void); void classes_glue_construct_227ee8(void);
void sub_00028D30(void); void classes_glue_construct_227f38(void);
void sub_00020970(void); void classes_glue_construct_227648(void); int classes_writes_construct_227648(GuestRange *, int);
void sub_0001D8F0(void); void classes_glue_construct_227308(void); int classes_writes_construct_227308(GuestRange *, int);
void sub_0001CB30(void); void classes_glue_construct_2270b8(void); int classes_writes_construct_2270b8(GuestRange *, int);
void sub_0001CD70(void); void classes_glue_construct_227118(void); int classes_writes_construct_227118(GuestRange *, int);
void sub_0001B6F0(void); void classes_glue_construct_226eac(void); int classes_writes_construct_226eac(GuestRange *, int);
void sub_0001C2E0(void); void classes_glue_construct_226fac(void); int classes_writes_construct_226fac(GuestRange *, int);
void sub_00021C50(void); void classes_glue_construct_227820(void); int classes_writes_state_with_scale(GuestRange *, int);
void sub_00026BF0(void); void classes_glue_construct_227c34(void);
void sub_00029160(void); void classes_glue_construct_227fe8(void); int classes_writes_construct_227fe8(GuestRange *, int);
void sub_0001C5E0(void); void classes_glue_construct_226ff8(void); int classes_writes_state_with_vector(GuestRange *, int);
void sub_0002DD90(void); void classes_glue_construct_228314(void);
void sub_00028260(void); void classes_glue_construct_227e38(void); int classes_writes_construct_227e38(GuestRange *, int);
void sub_00026900(void); void classes_glue_construct_227b98(void); int classes_writes_construct_227b98(GuestRange *, int);
void sub_00026D70(void); void classes_glue_construct_227c90(void); int classes_writes_construct_227c90(GuestRange *, int);
void sub_00027ED0(void); void classes_glue_construct_227d90(void); int classes_writes_construct_227d90(GuestRange *, int);
void memstr_glue_fill(void);
void sub_000DF0B0(void); void lists_glue_named_pool_add(void); int lists_writes_named_pool_add(GuestRange *, int);
void sub_000DEDF0(void); void lists_glue_reader_report(void);
void sub_000DD500(void); void lists_glue_reader_drop_file(void);
void sub_000DD540(void); void lists_glue_reader_read(void);
void sub_000DD4A0(void); void lists_glue_reader_open_file(void);
void sub_000DEDA0(void); void lists_glue_named_pool_index_of(void);
void sub_000D5270(void); void memstr_glue_str_compare_no_case(void);
void memstr_glue_copy(void);
void memstr_glue_length(void);
void memstr_glue_str_copy(void);
void memstr_glue_str_append(void);
void memstr_glue_copy64(void);
int vecmath_writes_ecx_mat4(GuestRange *, int);
int memstr_writes_fill_copy(GuestRange *, int);
int memstr_writes_copy64(GuestRange *, int);
int memstr_writes_none(GuestRange *, int);
int memstr_writes_str_copy(GuestRange *, int);
int memstr_writes_str_append(GuestRange *, int);
void rng_glue_next(void);
void vecmath_glue_vec2_add(void);
void vecmath_glue_vec4_sub(void);
void vecmath_glue_vec3_add_to(void);
void vecmath_glue_vec4_add_to(void);
void vecmath_glue_vec2_sub_from(void);
void vecmath_glue_vec3_sub_from(void);
void vecmath_glue_vec2_scale(void);
void vecmath_glue_vec4_scale(void);
void vecmath_glue_vec3_scale_by(void);
void vecmath_glue_vec4_scale_by(void);
void vecmath_glue_float_to_int_chop(void);
void vecmath_glue_float_to_int_nearest(void);
void vecmath_glue_fcos(void);
int vecmath_writes_ecx_vec2(GuestRange *, int);
int vecmath_writes_control_scratch(GuestRange *, int);
void vecmath_glue_div_sqrt(void);
void vecmath_glue_abs(void);
void vecmath_glue_cos(void);
void vecmath_glue_sin(void);
void sub_0017BAA0(void); void vecmath_glue_fast_atan2(void);
void sub_0007B880(void); void vecmath_glue_follow_step(void); int vecmath_writes_follow_step(GuestRange *, int);
void sub_0018CFB0(void); void vecmath_glue_quat_cross_dot(void); int vecmath_writes_quat_cross_dot(GuestRange *, int);
void sub_00053FF0(void); void vecmath_glue_ease_toward(void);
void sub_000F29B0(void); void lists_glue_link_pool_release_chain(void); int lists_writes_link_pool_release_chain(GuestRange *, int);
void sub_000F2CE0(void); void lists_glue_cell_map_place(void); int lists_writes_cell_map_place(GuestRange *, int);
void sub_000F2B20(void); void lists_glue_cell_map_construct(void); int lists_writes_cell_map_construct(GuestRange *, int);
void sub_000E53A0(void); void lists_glue_scene_cells_prepare(void);
void sub_000E2AB0(void); void lists_glue_node_cells_place(void); int lists_writes_node_cells_place(GuestRange *, int);
void sub_0017F670(void); void fft_glue_split_pass(void); int fft_writes_split_pass(GuestRange *, int);
void sub_000AB910(void); void rng_glue_random_offset_point(void); int rng_writes_offset_point(GuestRange *, int);
void sub_000D7330(void); void vecmath_glue_sphere_grow(void); int vecmath_writes_sphere_grow(GuestRange *, int);
void vecmath_glue_add(void);
void vecmath_glue_sub(void);
void vecmath_glue_scale(void);
void vecmath_glue_add_scaled(void);
void vecmath_glue_dot(void);
void vecmath_glue_length(void);
void vecmath_glue_length_sq(void);
void vecmath_glue_distance_sq(void);
void vecmath_glue_normalize(void);
void hash_get_value_glue(void);
void global_table_get_value_glue(void);
void sub_00110230(void); void table_owner_glue_get_value(void); int table_owner_writes_get_value(GuestRange *, int);
void small_glue_nothing(void);
void small_glue_global_250b6c_field_24(void);
int hash_writes_none(GuestRange *, int);
void sub_001047C0(void); void objects_glue_handle_place_object(void); int objects_writes_handle_place_object(GuestRange *, int);
void sub_000A9B10(void); void objects_glue_watching_dozen_step(void); int objects_writes_decline(GuestRange *, int);
void sub_000A9780(void); void objects_glue_watching_pair_step(void); int objects_writes_decline(GuestRange *, int);
void sub_00109820(void); void objects_glue_object_life_tick(void); int objects_writes_object_life_tick(GuestRange *, int);
void sub_0010BFB0(void); void objects_glue_attached_items_place(void); int objects_writes_attached_items_place(GuestRange *, int);
void sub_0010BDB0(void); void objects_glue_attached_effect_set_strength(void); int objects_writes_attached_effect_set_strength(GuestRange *, int);
void sub_00108A80(void); void objects_glue_placements_collect(void); int objects_writes_placements_collect(GuestRange *, int);
void sub_0010C320(void); void objects_glue_attached_lists_place(void); int objects_writes_attached_lists_place(GuestRange *, int);
void sub_000F86F0(void); void objects_glue_gui_script_number(void); int objects_writes_gui_script_number(GuestRange *, int);
void sub_000F87A0(void); void objects_glue_gui_script_vector(void); int objects_writes_gui_script_vector(GuestRange *, int);
void sub_000F8710(void); void widgets_glue_gui_number_or(void); int widgets_writes_gui_number_or(GuestRange *, int);
void sub_000F8750(void); void widgets_glue_gui_position(void); int widgets_writes_gui_position(GuestRange *, int);
void sub_000F8800(void); void widgets_glue_gui_colour(void); int widgets_writes_gui_colour(GuestRange *, int);
void sub_000FC6D0(void); void widgets_glue_tween_ease(void); int widgets_writes_tween_start(GuestRange *, int);
void sub_000FC7A0(void); void widgets_glue_tween_wave(void);
void sub_000FE7C0(void); void widgets_glue_script_screen_size(void); int widgets_writes_two_pushes(GuestRange *, int);
void sub_000FE810(void); void widgets_glue_script_screen_height(void); int widgets_writes_one_push(GuestRange *, int);
void sub_000FE830(void); void widgets_glue_script_safe_area(void);
void sub_000FE860(void); void widgets_glue_script_safe_area_x(void);
void sub_00100110(void); void objects_glue_picture_place_from_script(void); int objects_writes_picture_place_from_script(GuestRange *, int);
void sub_0006DCB0(void); void objects_glue_holder_set_property(void); int objects_writes_holder_set_property(GuestRange *, int);
void sub_0006E110(void); void objects_glue_number_chooser_set_property(void); int objects_writes_number_chooser_set_property(GuestRange *, int);
void sub_00111540(void); void objects_glue_variant_set_pick(void); int objects_writes_variant_set_pick(GuestRange *, int);
void sub_000D5410(void); void memstr_glue_format_into(void); int memstr_writes_format_into(GuestRange *, int);
void sub_000DB3C0(void); void memstr_glue_audio_folder_name(void); int memstr_writes_audio_folder_name(GuestRange *, int);
void sub_000D53D0(void); void memstr_glue_string_next_word(void);
void sub_000D5EF0(void); void vecmath_glue_quat_from_euler(void); int vecmath_writes_quat_from_euler(GuestRange *, int);
void sub_00111870(void); void vecmath_glue_facing_rotation(void); int vecmath_writes_facing_rotation(GuestRange *, int);
void sub_000D3D20(void); void vecmath_glue_sound_slot_in_range(void);
void sub_0009D620(void); void vecmath_glue_tilted_look_direction(void); int vecmath_writes_tilted_look_direction(GuestRange *, int);
void sub_00107D50(void); void animation_glue_kind_has_entry(void);
void sub_0001A730(void); void animation_glue_channel_root_speed(void); int animation_writes_channel_root_speed(GuestRange *, int);
void sub_0001A920(void); void animation_glue_channel_world_speed(void); int animation_writes_channel_world_speed(GuestRange *, int);
void sub_0010F680(void); void animation_glue_driven_track_set_position(void); int animation_writes_driven_track_set_position(GuestRange *, int);
void sub_0010F850(void); void animation_glue_track_vector_step(void);
void sub_000221A0(void); void hash_glue_live_target_ref(void);
void sub_001392C0(void); void objects_glue_lua_pop_one(void); int objects_writes_lua_pop_one(GuestRange *, int);
void sub_001392D0(void); void objects_glue_lua_pop(void); int objects_writes_lua_pop(GuestRange *, int);
void sub_00139430(void); void objects_glue_lua_is_number(void); int objects_writes_lua_is_number(GuestRange *, int);
void sub_000D6B80(void); void matrix_glue_rotation_matrix_to_quat(void); int matrix_writes_rotation_matrix_to_quat(GuestRange *, int);
void sub_000D6B90(void); void memstr_glue_placement_copy(void); int memstr_writes_placement_copy(GuestRange *, int);
void sub_0010BC40(void); void hash_glue_object_by_id(void);
void sub_000A6F60(void); void hash_glue_target_ref_resolve(void);
void sub_000A70A0(void); void hash_glue_target_ref_refresh(void); int hash_writes_target_ref_refresh(GuestRange *, int);
void sub_000A6FD0(void); void hash_glue_target_ref_set(void); int hash_writes_target_ref_set(GuestRange *, int);
void sub_000A7010(void); void hash_glue_target_ref_set_at(void);
void sub_000A74D0(void); void hash_glue_nearest_target_offer(void); int hash_writes_nearest_target_offer(GuestRange *, int);
void sub_000A70E0(void); void hash_glue_target_ref_copy(void); int hash_writes_target_ref_copy(GuestRange *, int);
void sub_000A7490(void); void hash_glue_target_holder_ref(void); int hash_writes_target_holder_ref(GuestRange *, int);
void sub_000A6F50(void); void hash_glue_target_ref_is_live(void);
int vecmath_writes_ecx_vec(GuestRange *, int);
int vecmath_writes_none(GuestRange *, int);
void sub_00030220(void); void memory_glue_class_228388_delete(void);
void sub_00044590(void); void memory_glue_class_229328_delete(void);
void sub_00062F10(void); void memory_glue_class_235160_delete(void);
void sub_00065610(void); void memory_glue_class_22adf4_delete(void);
void sub_00066D90(void); void memory_glue_class_22af4c_delete(void);
void sub_0006B060(void); void memory_glue_class_22b360_delete(void);
void sub_000591C0(void); void memory_glue_class_229fb4_delete(void);
void sub_00039060(void); void memory_glue_keyed_five_add(void);
void sub_000390C0(void); void memory_glue_keyed_pair_add(void);
void sub_00039120(void); void memory_glue_keyed_word_add(void);
void sub_00039B30(void); void memory_glue_keyed_vector_insert_at(void);
void sub_0003AF20(void); void sounds_glue_vehicle_horn_step(void);
void sub_0003B020(void); void sounds_glue_vehicle_tires_step(void);
void sub_0003B490(void); void sounds_glue_vehicle_engine_step(void);
void sub_0003A940(void); void sounds_glue_vehicle_show_start(void);
void sub_0003BFF0(void); void sounds_glue_cue_repeater_step(void);
void sub_0003C120(void); void sounds_glue_cue_repeater_ask(void);
void sub_00037030(void); void memory_glue_class_2289fc_construct(void);
void sub_0001E870(void); void damage_glue_ability_change(void);
void sub_00058C30(void); void movement_glue_hold_make_body(void);
void sub_00052F20(void); void locomotion_glue_mover_once_state(void);
void sub_00053160(void); void locomotion_glue_mover_in_hand_state(void);
void sub_000532F0(void); void locomotion_glue_mover_thing_state(void);
void sub_00054B20(void); void locomotion_glue_mover_air_state(void);
void sub_00054C60(void); void locomotion_glue_mover_fall_state(void);
void sub_000555D0(void); void locomotion_glue_mover_ability_state(void);
void sub_00055700(void); void locomotion_glue_mover_ability_once_state(void);
void sub_00055D20(void); void locomotion_glue_mover_first_state(void);
void sub_00053540(void); void locomotion_glue_mover_turn_clips(void);
void sub_000536B0(void); void locomotion_glue_mover_stand(void);
void sub_00069810(void); void resources_glue_spawn_request_read(void);

void sub_000D78C0(void);
void geometry_glue_mat34_set_rotation_identity(void);
int geometry_writes_ecx_30(GuestRange *, int);
void sub_00117320(void);
void leaves_glue_flags_a8_bit4(void);
int leaves_writes_none(GuestRange *, int);
void sub_0011EFF0(void);
void leaves_glue_flag_12d_or_flags_11c(void);
void sub_000FD600(void); void records_glue_owner_reset_record_slots(void); int records_writes_owner_reset_record_slots(GuestRange *, int);
void sub_000FF250(void);
void records_glue_record_248_at(void);
void sub_000FF280(void); void records_glue_construct_record_248(void); int records_writes_construct_record_248(GuestRange *, int);
void sub_000FF390(void); void records_glue_construct_record_248_set(void); int records_writes_construct_record_248_set(GuestRange *, int);
void sub_001347D0(void);
void geometry_glue_frame_mirror(void);
int geometry_writes_ecx_c_24(GuestRange *, int);
void sub_00043610(void);
void leaves_glue_value_58_low_or_kind(void);
void sub_0009A230(void);
void sub_000A8540(void); void ids_glue_class_448598fe_is(void);
void sub_000A4E60(void); void ids_glue_class_e05ff757_is(void);
void sub_000A2140(void); void ids_glue_class_b0011e79_is(void);
void sub_0009A8C0(void); void ids_glue_class_d995479a_is(void);
void sub_000A1250(void); void ids_glue_class_6460cab8_is(void);
void ids_glue_is_one_of_five_ids(void);
void ids_glue_is_one_of_five_ids_b(void);
void sub_000E8640(void);
void leaves_glue_command_push4(void);
int leaves_writes_command_push4(GuestRange *, int);
void sub_000F88F0(void);
void geometry_glue_point_in_limits(void);
void sub_000E65A0(void);
void handles_glue_handle_in_use(void);
void sub_00172640(void);
void arrays_glue_record48_at(void);
void sub_00011630(void);
void leaves_glue_child_10_set_2c(void);
int leaves_writes_child_10_set_2c(GuestRange *, int);
void sub_00011F40(void);
void leaves_glue_child_28_set_48(void);
int leaves_writes_child_28_set_48(GuestRange *, int);
void sub_000C6FE0(void);
void arrays_glue_ptr_array_compact(void);
int arrays_writes_ptr_array_compact(GuestRange *, int);
void sub_00123760(void);
void arrays_glue_record8_contains(void);
int leaves_writes_arg0_byte(GuestRange *, int);
void sub_000B8C00(void);
void geometry_glue_mat34_rotate_vec(void);
int leaves_writes_ecx_16(GuestRange *, int);

void sub_000FDB40(void);
void lists_glue_list20_append(void);
int lists_writes_list20_append(GuestRange *, int);
void sub_00123640(void);
void leaves_glue_set_direction_and_scalar(void);
int leaves_writes_ecx_8_20(GuestRange *, int);
void sub_000B75D0(void);
void geometry_glue_segment_pick_end(void);
int geometry_writes_arg1_16(GuestRange *, int);
void sub_0004F710(void);
void ids_glue_kind_d8_is_one_of_two(void);
void sub_0018A4E0(void);
void leaves_glue_set_vec4_10(void);
int leaves_writes_ecx_10_16(GuestRange *, int);
void sub_0004F6F0(void);
void ids_glue_kind_d8_is_not_f1be7e52(void);
void sub_0009C330(void); void ids_glue_current_state_id(void);
void sub_00172630(void);
void arrays_glue_record32_at(void);
void sub_000FF180(void);
void records_glue_record_248_float_14c(void);
void sub_000B8B80(void);
void geometry_glue_mat4_point_to_local(void);
void sub_0006DC80(void);
void timing_glue_cooldown_elapsed(void);
int timing_writes_ecx_58_4(GuestRange *, int);

void sub_0005BC30(void);
void timing_glue_blend_toward(void);
int leaves_writes_ecx_8(GuestRange *, int);
void sub_00017ED0(void);
void timing_glue_timer_then_drive(void);
int leaves_writes_ecx_12(GuestRange *, int);
void sub_0001A8A0(void);
void arrays_glue_slot_70_has_20(void);
void sub_000E6410(void);
void sub_000E64F0(void); void handles_glue_texture_header_make(void); int handles_writes_texture_header_make(GuestRange *, int);
void sub_000E65D0(void); void handles_glue_texture_data_ask(void);
void handles_glue_handle_add_use(void);
int handles_writes_handle_add_use(GuestRange *, int);
void sub_000E5FF0(void); void handles_glue_handle_owner_set_handle(void); int handles_writes_handle_owner_set_handle(GuestRange *, int);
void sub_000E5F30(void); void handles_glue_shared_state_copy(void); int handles_writes_shared_state_copy(GuestRange *, int);
void sub_000E5B70(void); void handles_glue_state_record_copy_construct(void); int handles_writes_state_record_copy_construct(GuestRange *, int);
void sub_000E5B50(void); void handles_glue_state_record_clone(void); int handles_writes_state_record_clone(GuestRange *, int);
void sub_000E6430(void); void handles_glue_handle_release_use(void); int handles_writes_handle_release_use(GuestRange *, int);
void sub_000E60E0(void); void handles_glue_state_record_destroy(void); int handles_writes_state_record_destroy(GuestRange *, int);
void sub_000E5BE0(void); void handles_glue_state_record_delete(void); int handles_writes_state_record_delete(GuestRange *, int);
void sub_000CE9A0(void); void handles_glue_held_entries_resolve(void); int handles_writes_decline(GuestRange *, int);
void sub_000F30C0(void); void handles_glue_skin_store_slot_clear(void);
void sub_000F7180(void); void handles_glue_boned_model_forget(void);
void sub_000F08B0(void); void handles_glue_skinned_model_forget(void);
void sub_000CE6C0(void); void handles_glue_skin_slot_clear(void);
void sub_000F4670(void);
void geometry_glue_segment_cross_height(void);
int geometry_writes_segment_cross_height(GuestRange *, int);
void sub_000B0D20(void);
void geometry_glue_lerp(void);
void sub_00132900(void);
void leaves_glue_position_from_attached(void);
int leaves_writes_arg0_16(GuestRange *, int);
void sub_00012A70(void);
void globals_glue_flags_by_f4(void);

void sub_000E2B90(void);
void geometry_glue_clamp_sum_to_count(void);
void sub_000E6720(void);
void geometry_glue_bits_interleave(void);
void sub_000D3020(void);
void leaves_glue_nonzero_0c(void);
void sub_000F8C10(void);
void arrays_glue_pair_set_find(void);
void sub_000B7650(void);
void leaves_glue_gather_tagged_points(void);
int leaves_writes_tagged_points(GuestRange *, int);
void sub_000A7050(void);
void leaves_glue_copy_20(void);
int leaves_writes_ecx_20(GuestRange *, int);
void sub_000B7120(void);
void leaves_glue_scaled_tagged_points(void);
void sub_000B8C70(void);
void geometry_glue_mat3_combine_rows(void);

void sub_000B7690(void);
void geometry_glue_get_vec4_20(void);
void sub_00165710(void);
void leaves_glue_get_vec4_10(void);
void sub_000C0A50(void);
void leaves_glue_set_vec4_50(void);
int leaves_writes_ecx_50_16(GuestRange *, int);
void sub_0009B7A0(void);
void handles_glue_handle_10_set_2c(void);
int handles_writes_handle_10_set_2c(GuestRange *, int);
void sub_000F8DC0(void);
void arrays_glue_dword_stack_top(void);
void sub_00013D30(void);
void ids_glue_is_one_of_six_ids(void);
void sub_000A7080(void);
void leaves_glue_copy_12(void);
int leaves_writes_ecx_12b(GuestRange *, int);
void sub_000B9700(void);
void leaves_glue_le_field_8(void);
void sub_000B97A0(void);
void arrays_glue_ptr_set_find(void);
void sub_000C80F0(void);
void geometry_glue_mat34_transpose3(void);
void sub_000F1800(void);
void timing_glue_phase_flip(void);
int timing_writes_ecx_30_8(GuestRange *, int);
void sub_00122CF0(void);
void globals_glue_global_2591ac_nonneg(void);
void sub_000CCE70(void);
void leaves_glue_dequant_s16x3_at_2(void);
int leaves_writes_arg0_12(GuestRange *, int);
void sub_000CCEC0(void);
void leaves_glue_dequant_s16x3_at_8(void);
void sub_000D7900(void);
void geometry_glue_mat3_transpose_mul(void);
void sub_000A6F70(void);
void classes_glue_init_from_278bec(void);
void sub_000C0D40(void);
void leaves_glue_write_transform_record(void);
int leaves_writes_arg2_80(GuestRange *, int);
void sub_00052010(void);
void sub_000514A0(void); void ids_glue_is_player_kind(void); int ids_writes_is_player_kind(GuestRange *, int);
void ids_glue_is_one_of_two_ids(void);

void sub_000B0BF0(void);
void timing_glue_ramp_28(void);
int timing_writes_ecx_28_4(GuestRange *, int);
void sub_000B0D40(void);
void geometry_glue_vec3_lerp(void);
void sub_0009D4B0(void);
void leaves_glue_set_point_scaled(void);
int leaves_writes_set_point_scaled(GuestRange *, int);
void sub_0012B840(void);
void leaves_glue_flag_b3_bit1(void);
void sub_0004F4E0(void);
void ids_glue_is_38082939_or_a75ffaeb(void);
void sub_0007E450(void);
void leaves_glue_flag_240_as_float(void);
void sub_000F0940(void);
void leaves_glue_apply_update_record(void);
int leaves_writes_apply_update_record(GuestRange *, int);
void sub_000F3EC0(void);
void timing_glue_accumulate_858(void);
int timing_writes_ecx_858_4(GuestRange *, int);
void sub_000A7420(void);
void ids_glue_is_53cdbfe2_or_a75ffaeb(void);
void sub_000621E0(void);
void ids_glue_is_one_of_four_ids(void);
void sub_000154D0(void);
void ids_glue_is_one_of_six_ids_b(void);
void sub_000AB640(void);
void leaves_glue_set_target_if_weighted(void);
int leaves_writes_ecx_44_13(GuestRange *, int);
void sub_0009D6B0(void);
void leaves_glue_any_active(void);
void sub_00082560(void);
void leaves_glue_field_30_eq_38(void);
void sub_000C2580(void);
void geometry_glue_inverse_scale_matrix(void);
int geometry_writes_arg0_30(GuestRange *, int);
void sub_000FF220(void); void records_glue_record_248_set_row_third(void); int records_writes_record_248_set_row_third(GuestRange *, int);
void sub_000FF1E0(void);
void records_glue_record_248_set_float(void);
void sub_000FEF30(void); void records_glue_retire_record_node(void); int records_writes_retire_record_node(GuestRange *, int);
int records_writes_record_248_set_float(GuestRange *, int);

void sub_000144C0(void);
void geometry_glue_float_max(void);
void sub_000606D0(void);
void leaves_glue_copy_3c(void);
int leaves_writes_ecx_3c(GuestRange *, int);
void sub_0004C990(void);
void ids_glue_not_kind_90_48c1b938(void);
void sub_000A4EA0(void);
void leaves_glue_flag_37_or_34(void);
void sub_000C2820(void);
void leaves_glue_add_vec4_100(void);
int leaves_writes_ecx_100_16(GuestRange *, int);
void sub_0012D8A0(void);
void leaves_glue_field_8_positive(void);
void sub_000FF1A0(void);
void sub_001146D0(void); void records_glue_motor_curves_step(void); int records_writes_motor_curves_step(GuestRange *, int);
void records_glue_record_248_field_17c(void);
void sub_000E7080(void);
void leaves_glue_command_push6(void);
int leaves_writes_command_push6(GuestRange *, int);
void sub_00016950(void);
void leaves_glue_rescale_point(void);
int leaves_writes_rescale_point(GuestRange *, int);
void sub_000A7460(void);
void leaves_glue_get_point_50_if_84(void);
void sub_000E9060(void);
void timing_glue_phase_flip_450(void);
int timing_writes_ecx_450_1(GuestRange *, int);
void sub_001049F0(void);
void timing_glue_frame_timing_setup(void);
int timing_writes_frame_timing_setup(GuestRange *, int);
void sub_00104C00(void);
void timing_glue_countdown_3040(void);
int timing_writes_ecx_303c_8(GuestRange *, int);
void sub_00122CE0(void);
void globals_glue_global_286804_positive(void);
void sub_000F4810(void);
void geometry_glue_extrapolate_pairs(void);
int geometry_writes_extrapolate_pairs(GuestRange *, int);
void sub_00022230(void);
void timing_glue_global_timers_sub(void);
int timing_writes_global_timers(GuestRange *, int);
void sub_00037C60(void);
void leaves_glue_add_float_4(void);
int leaves_writes_ecx_4_4(GuestRange *, int);
void sub_0007E620(void);
void leaves_glue_flag_130_bit2(void);

void sub_0007E650(void);
void leaves_glue_flag_130_bit0(void);
void sub_00086D60(void);
void leaves_glue_mark_dirty_tree(void);
int leaves_writes_mark_dirty_tree(GuestRange *, int);
void sub_0009D320(void);
void timing_glue_grow_to_limit(void);
int timing_writes_ecx_8_4(GuestRange *, int);
void sub_000D3CC0(void);
void leaves_glue_clear_pending_80(void);
int leaves_writes_clear_pending_80(GuestRange *, int);
void sub_001115C0(void);
void ids_glue_as_type_f4934ff7(void);
void sub_0009DDF0(void);
void lists_glue_list_10_find_3c(void);
void sub_0004C3F0(void);
void leaves_glue_scale_by_kind_10(void);
int leaves_writes_scale_by_kind(GuestRange *, int);
void sub_0004C450(void);
void leaves_glue_scale_by_kind_0c(void);
void sub_0005A600(void);
void globals_glue_table_248090_next_float(void);
void sub_0006BD30(void);
void globals_glue_active_object_3c(void);
void sub_000817D0(void);
void leaves_glue_block_130_4c_first(void);
void sub_000FF160(void);
void records_glue_record_248_float_10(void);
void sub_00012060(void);
void leaves_glue_addr_bc_or_null(void);
void sub_0001A840(void);
void leaves_glue_field_20_first(void);
void sub_00111460(void);
void memory_glue_arena_offset(void);
void sub_001114A0(void); void memory_glue_arena_ref_init(void); int memory_writes_arena_ref_init(GuestRange *, int);
void sub_00111470(void);
void memory_glue_arena_alloc_a(void);
int memory_writes_arena_alloc_a(GuestRange *, int);
void sub_001114D0(void);
void memory_glue_arena_alloc_b(void);
int leaves_writes_arena_alloc_b(GuestRange *, int);
void sub_000F8870(void);
void geometry_glue_get_extent(void);
int geometry_writes_arg0_8(GuestRange *, int);

void sub_000F88B0(void);
void geometry_glue_get_extent_78(void);
void sub_000E5A40(void);
void geometry_glue_set_scale_2d(void);
int geometry_writes_ecx_20_20(GuestRange *, int);
void sub_00110270(void);
void sub_0010E6A0(void); void arrays_glue_named_pool_fill(void); int arrays_writes_decline(GuestRange *, int);
void sub_0010E620(void); void arrays_glue_named_pool_remove(void);
void sub_0010E8C0(void); void arrays_glue_named_pool_destroy(void);
void arrays_glue_map_insert(void);
int arrays_writes_map_insert(GuestRange *, int);
void sub_000DB950(void);
void arrays_glue_in_list4_be8(void); void sub_000DB160(void); void arrays_glue_resource_level_has_block(void);
void sub_000B9BC0(void);
void memory_glue_memcpy_cdecl(void);
int memory_writes_memcpy_cdecl(GuestRange *, int);
void sub_000D2A00(void);
void leaves_glue_nonzero_08(void);
void sub_000D99A0(void);
void memory_glue_span_take(void);
int leaves_writes_ecx_8_8(GuestRange *, int);
void sub_000D81A0(void);
void globals_glue_global_250a9c_span(void);
void sub_00016890(void);
void leaves_glue_set_x_only(void);

void sub_00181250(void);
void leaves_glue_not_next_index(void);
void sub_000667E0(void);
void ids_glue_is_one_of_three_ids(void);
void sub_000FD780(void);
void arrays_glue_dword_stack_dd0_top(void);
void sub_000F7F60(void); void memory_glue_thing56_array_make(void); int memory_writes_thing56_array_make(GuestRange *, int);
void sub_000F8110(void);
void memory_glue_bitstream_read(void);
int memory_writes_ecx_5(GuestRange *, int);
void memory_glue_heap_free(void);
int memory_writes_heap_free(GuestRange *, int);
void memory_glue_heap_dealloc(void);
int memory_writes_heap_dealloc(GuestRange *, int);
void sub_000B8080(void);
void leaves_glue_zero16_arg1(void);
int leaves_writes_arg1_16b(GuestRange *, int);
void sub_000B80A0(void);
void leaves_glue_zero_vectors(void);
int leaves_writes_zero_vectors(GuestRange *, int);
void sub_000B80D0(void);
void leaves_glue_zero16(void);
int leaves_writes_arg0_16b(GuestRange *, int);
void sub_000DE520(void);
void leaves_glue_node_activate(void);
int leaves_writes_node_activate(GuestRange *, int);
void sub_000CB880(void);
void arrays_glue_u16_array_erase(void);
int arrays_writes_u16_array_erase(GuestRange *, int);
void sub_000CB7D0(void); void arrays_glue_record18_erase(void); int arrays_writes_record18_erase(GuestRange *, int);
void sub_00021490(void);
void leaves_glue_flag_4c_if_zero(void);
int leaves_writes_ecx_4c_4(GuestRange *, int);
void sub_00113FA0(void);
void ids_glue_classify_id(void);
void sub_00171F20(void);
void leaves_glue_reset_record_flags(void);
int leaves_writes_reset_record_flags(GuestRange *, int);
void sub_00121100(void); void classes_glue_class_236ecc_reset(void); int classes_writes_ecx_vtable(GuestRange *, int);
void sub_000DA9E0(void); void classes_glue_construct_2339f8(void);
void sub_0011CDD0(void); void geometry_glue_place_list_items(void); int geometry_writes_place_list_items(GuestRange *, int);
void sub_0011A9A0(void); void geometry_glue_placement_group_move(void); int geometry_writes_placement_group_move(GuestRange *, int);
void sub_000F2630(void);
void classes_glue_copy_construct_234e24(void);
int classes_writes_ecx_3d(GuestRange *, int);
void sub_000E2470(void);
void sub_000E23C0(void); void classes_glue_construct_234308_copy(void); int classes_writes_construct_234308_copy(GuestRange *, int);
void sub_000E8520(void); void classes_glue_swaying_plants_load(void);
void sub_000E79D0(void); void classes_glue_one_state_model_destroy(void);
void sub_000E7990(void); void classes_glue_one_state_model_load(void);
void sub_000E4F00(void); void classes_glue_lamp_model_load(void);
void sub_000E4DB0(void); void classes_glue_ten_word_model_load(void);
void sub_000E1B50(void); void classes_glue_skin_pose_part_state(void);
void sub_000E19C0(void); void classes_glue_skin_pose_destroy(void);
void sub_000E1BD0(void); void classes_glue_skin_pose_change_states(void);
void sub_000E1FC0(void); void classes_glue_skin_pose_load(void);
void sub_000E1C60(void); void classes_glue_skin_pose_construct_copy(void);
void sub_000E6930(void); void classes_glue_parts_state_destroy(void);
void sub_000E6990(void); void classes_glue_parts_state_load(void);
void sub_000E68B0(void); void classes_glue_parts_state_construct_copy(void);
void classes_glue_construct_234308(void);
int classes_writes_ecx_e4(GuestRange *, int);
void sub_000F25F0(void);
void sub_000E7CF0(void); void classes_glue_entry_chain_construct(void); int classes_writes_entry_chain_construct(GuestRange *, int);
void sub_000E0090(void); void classes_glue_drawn_state_make(void); int classes_writes_drawn_state_make(GuestRange *, int);
void sub_000E00B0(void); void classes_glue_parted_mesh_make(void); int classes_writes_parted_mesh_make(GuestRange *, int);
void sub_000E3300(void); void classes_glue_class_234770_make(void); int classes_writes_class_234770_make(GuestRange *, int);
void sub_000E5600(void); void classes_glue_class_234770_destroy(void); int classes_writes_class_234770_destroy(GuestRange *, int);
void sub_000E00D0(void); void classes_glue_sky_make(void); int classes_writes_sky_make(GuestRange *, int);
void sub_000E00F0(void); void classes_glue_skin_state_make(void); int classes_writes_skin_state_make(GuestRange *, int);
void sub_000E95B0(void); void classes_glue_lamp_make(void); int classes_writes_lamp_make(GuestRange *, int);
void sub_000E9530(void); void classes_glue_angle_parameters_make(void); int classes_writes_angle_parameters_make(GuestRange *, int);
void sub_000E9550(void); void classes_glue_kind8_parameters_make(void); int classes_writes_kind8_parameters_make(GuestRange *, int);
void sub_000E9590(void); void classes_glue_ten_parameters_make(void); int classes_writes_ten_parameters_make(GuestRange *, int);
void sub_000E01E0(void); void classes_glue_grid_surface_make(void);
void sub_000E7DA0(void); void classes_glue_grid_surface_load(void);
void sub_000EC9F0(void); void classes_glue_screen_quads_make(void);
void sub_00103ED0(void); void classes_glue_flowing_text_delete(void);
void sub_000F86E0(void); void classes_glue_class_2350a4_destroy(void); int classes_writes_decline(GuestRange *, int);
void sub_000F8970(void); void widgets_glue_scripted_delete(void); int widgets_writes_decline(GuestRange *, int);
void sub_000FEDC0(void); void widgets_glue_gui_module_start(void);
void sub_000FEE00(void); void widgets_glue_gui_module_end(void);
void sub_000FE710(void); void widgets_glue_gui_part_at_path(void); int widgets_writes_gui_part_at_path(GuestRange *, int);
void sub_000FFD70(void); void widgets_glue_menu_module_start(void);
void sub_00100C70(void); void widgets_glue_script_controllers_register(void);
void sub_00101970(void); void widgets_glue_typeface_by_name(void);
void sub_000F8E50(void); void widgets_glue_gui_widget_method_call(void);
void sub_000FD8F0(void); void widgets_glue_menu_widget_method_call(void);
void sub_000FA2A0(void); void widgets_glue_model_widget_node(void);
void sub_000FA4F0(void); void widgets_glue_moving_node_step(void);
void sub_000FAD20(void); void widgets_glue_model_widget_model_set(void);
void sub_000FBCC0(void); void widgets_glue_widget_handler_push(void); int widgets_writes_widget_handler_push(GuestRange *, int);
void sub_000FBCF0(void); void widgets_glue_widget_table_text(void);
void sub_000FBEA0(void); void widgets_glue_widget_construct(void);
void sub_000FD0B0(void); void widgets_glue_list_widget_model_set(void);
void sub_000FDDA0(void); void widgets_glue_menu_destroy(void);
void sub_00100090(void); void widgets_glue_picture_destroy(void);
void sub_00100440(void); void widgets_glue_picture_delete(void);
void sub_00104100(void); void widgets_glue_shape_delete(void);
void sub_00062DB0(void); void classes_glue_script_create_register(void); int classes_writes_script_create_register(GuestRange *out, int max);
void sub_0005E620(void); void classes_glue_hud_classes_register(void);
void sub_0010B660(void); void classes_glue_object_functions_register(void);
void sub_00114520(void); void classes_glue_music_functions_register(void);
void sub_001146B0(void); void classes_glue_weapon_event_functions_register(void);
void sub_00114A80(void); void classes_glue_spawn_site_functions_register(void);
void sub_00114C50(void); void classes_glue_weapon_functions_register(void);
void sub_0011A040(void); void classes_glue_mesh_functions_register(void);
void sub_0011C6E0(void); void classes_glue_task_functions_register(void);
void sub_0011E400(void); void classes_glue_particle_functions_register(void);
void sub_0005EA70(void); void classes_glue_hud_classes_unregister(void);
void sub_0005C910(void); void classes_glue_class_2361b8_delete(void);
void sub_0006D330(void); void classes_glue_marked_things_delete(void);
void sub_0006BCE0(void); void classes_glue_game_objects_end(void);
void sub_0006ACA0(void); void classes_glue_level_places_destroy(void);
void sub_0005A5F0(void); void classes_glue_timed_table_destroy(void);
void sub_00061A80(void); void classes_glue_script_method_of_base(void);
void sub_00059480(void); void classes_glue_class_229fb4_create(void);
void sub_0005DCA0(void); void classes_glue_system_object_delete_from_third(void);
void sub_000624B0(void); void classes_glue_class_2350a4_delete(void);
void sub_00101010(void); void classes_glue_block_picture_item_delete(void);
void sub_0011A140(void); void classes_glue_named_keeper_delete(void);
void sub_0005C8F0(void); void classes_glue_class_22a6b0_delete(void);
void sub_0006DB80(void); void classes_glue_class_22b848_delete(void);
void sub_001012C0(void); void classes_glue_class_2354bc_delete(void);
void sub_000602B0(void); void classes_glue_hud_display_22a944_construct(void);
void sub_000619F0(void); void classes_glue_hud_display_22aa6c_construct(void);
void sub_00062270(void); void classes_glue_hud_display_22aac4_construct(void);
void sub_000623F0(void); void classes_glue_hud_display_22aaf0_construct(void);
void sub_000624F0(void); void classes_glue_hud_display_22ab14_construct(void);
void sub_00062910(void); void classes_glue_hud_display_22abf8_construct(void);
void sub_00062B20(void); void classes_glue_hud_display_22ac1c_construct(void);
void sub_00102370(void); void classes_glue_class_235550_delete(void);
void sub_00104050(void); void classes_glue_class_2355e4_delete(void);
void sub_00104510(void); void classes_glue_class_235628_delete(void);
void sub_00103E60(void); void classes_glue_class_2355c4_destroy(void);
void sub_0008C2B0(void); void classes_glue_class_22ecd8_destroy(void);
void sub_00066610(void); void classes_glue_class_22ae78_copy(void); int classes_writes_class_22ae78_copy(GuestRange *, int);
void sub_00063970(void); void classes_glue_class_vtables_sample(void);
void sub_000838F0(void); void classes_glue_owner_of_parts_delete(void);
void sub_0007B150(void); void classes_glue_acting_part_delete(void);
void sub_00092120(void); void classes_glue_class_22eff0_delete(void);
void sub_0008DB10(void); void classes_glue_character_group_delete(void);
void sub_00089720(void); void classes_glue_powerup_keeper_delete(void);
void sub_000764C0(void); void classes_glue_polled_set_delete(void);
void sub_00081490(void); void classes_glue_listener_with_list_delete(void);
void sub_0007BF60(void); void classes_glue_class_22c738_delete(void);
void sub_0010D4A0(void); void classes_glue_class_235ca8_delete(void);
void sub_0011C820(void); void classes_glue_prop_base_delete(void); int classes_writes_prop_base_delete(GuestRange *, int);
void sub_0011C6F0(void); void classes_glue_class_236ab8_construct(void);
void sub_00068B50(void); void classes_glue_class_22afa4_delete(void);
void sub_000665F0(void); void classes_glue_object_pair_table_delete(void);
void classes_glue_construct_234e24(void);
void sub_000C3A10(void);
void leaves_glue_add_14(void);
int leaves_writes_ecx_14_4(GuestRange *, int);
void sub_000FBFF0(void);
void lists_glue_list_move_to_tail(void);
int lists_writes_list_move_to_tail(GuestRange *, int);

void sub_000F8160(void);
void sub_000F83D0(void); void memory_glue_text_stored_bytes(void); int memory_writes_text_stored_bytes(GuestRange *, int);
void sub_001013E0(void); void memory_glue_text_with_values(void);
void sub_000F8250(void); void memory_glue_runs_unpack(void); int memory_writes_runs_unpack(GuestRange *, int);
void sub_000F84A0(void); void memory_glue_text_get(void); int memory_writes_text_get(GuestRange *, int);
void sub_000F7FC0(void); void memory_glue_particle_pool_construct(void);
void memory_glue_bitstream_read_bytes(void);
int memory_writes_bitstream_read_bytes(GuestRange *, int);
void sub_0006B7E0(void);
void ids_glue_is_e60ee861_or_4bc2f208(void);
void sub_001131D0(void);
void lists_glue_list_18_find(void);
void sub_000417A0(void);
void leaves_glue_flags_any(void);
void sub_00105C20(void);
void leaves_glue_flag_c6_and_189(void);
void sub_0001E280(void);
void leaves_glue_copy_tagged16(void);
int leaves_writes_ecx_16b(GuestRange *, int);
void sub_00066840(void);
void sub_00066850(void); void leaves_glue_drawable_position(void); int leaves_writes_none(GuestRange *, int);
void leaves_glue_field_40_24_or_4(void);
void sub_00108000(void);
void leaves_glue_set_flag_80(void);
int leaves_writes_owner_2c(GuestRange *, int);
void sub_000F3360(void);
void leaves_glue_lod_level_distance(void);

void sub_000507B0(void);
void sub_0006D4B0(void); void lists_glue_pooled_list_init_bytes20(void); int lists_writes_pooled_list_init_bytes20(GuestRange *, int);
void sub_00066780(void); void lists_glue_pooled_list_init_bytes100(void); int lists_writes_pooled_list_init_bytes100(GuestRange *, int);
void sub_00061320(void); void lists_glue_pooled_list_init_bytes24(void); int lists_writes_pooled_list_init_bytes24(GuestRange *, int);
void sub_000F8C90(void); void lists_glue_pair_list_construct(void); int lists_writes_pair_list_construct(GuestRange *, int);
void sub_000FD6F0(void); void lists_glue_queue_list_construct(void); int lists_writes_queue_list_construct(GuestRange *, int);
void sub_001030D0(void); void lists_glue_text_piece_list_construct(void); int lists_writes_text_piece_list_construct(GuestRange *, int);
void sub_00075470(void); void lists_glue_construct_thread_pool(void); int lists_writes_construct_thread_pool(GuestRange *, int);
void sub_00075430(void); void lists_glue_pool_release(void); int lists_writes_pool_release(GuestRange *, int);
void sub_00081140(void); void lists_glue_pooled_list_construct(void); int lists_writes_pooled_list_construct(GuestRange *, int);
void sub_000748F0(void); void lists_glue_list_insert_value16(void); int lists_writes_list_insert_value16(GuestRange *, int);
void sub_000709E0(void); void lists_glue_owning_list_erase(void);
void sub_00070CF0(void); void lists_glue_member_owner_destroy(void);
void sub_00081380(void); void lists_glue_listener_with_list_destruct(void);
void sub_0006D860(void); void lists_glue_marked_things_destroy(void);
void sub_00081420(void); void lists_glue_listener_with_list_construct(void);
void sub_0008D880(void); void lists_glue_character_group_destruct(void);
void sub_000894E0(void); void lists_glue_powerup_keeper_destruct(void);
void sub_00076240(void); void lists_glue_polled_set_destruct(void);
void sub_0006B080(void); void lists_glue_landing_zones_destruct(void);
void lists_glue_pool_thread_free_list(void);
int lists_writes_pool_thread_free_list(GuestRange *, int);
void sub_0008C370(void);
void ids_glue_is_one_of_four_ids_b(void);
void sub_001161B0(void);
void classes_glue_reset_114(void);
int classes_writes_ecx_114_20(GuestRange *, int);
void sub_000FBC60(void);
void leaves_glue_set_flag_4(void);
int leaves_writes_set_flag_4(GuestRange *, int);
void sub_000C0A40(void);
void leaves_glue_set_vec4_40(void);
int leaves_writes_ecx_40_16(GuestRange *, int);
void sub_00089870(void);
void arrays_glue_table_249ae0_at(void);
void sub_00089850(void);
void arrays_glue_index_below_3(void);
void sub_0010C4D0(void);
void lists_glue_construct_two_lists(void);
int lists_writes_ecx_30b(GuestRange *, int);
void sub_0010D710(void); void classes_glue_class_235d8c_destroy(void); int classes_writes_class_235d8c_destroy(GuestRange *, int);
void sub_0010D850(void); void classes_glue_class_235d8c_delete(void); int classes_writes_class_235d8c_delete(GuestRange *, int);
void sub_0010E150(void);
void classes_glue_construct_235dc8(void);
int classes_writes_ecx_1a(GuestRange *, int);

void sub_000C36D0(void);
void classes_glue_init_c36d0(void);
int leaves_writes_ecx_18(GuestRange *, int);
void sub_00165160(void);
void nodes_glue_construct_23a35c(void);
int nodes_writes_construct_23a35c(GuestRange *, int);
void sub_00101300(void);
void memory_glue_widen_string(void);
int memory_writes_widen_string(GuestRange *, int);
void sub_000D5480(void);
void memory_glue_ascii_lower(void);
void sub_000C8260(void);
void geometry_glue_mat3_transform3(void);
int geometry_writes_ecx_48(GuestRange *, int);
void sub_000E6380(void);
void handles_glue_handle_position(void);
int handles_writes_edx_12(GuestRange *, int);
void sub_000F35B0(void);
void sub_000F3540(void); void lists_glue_listeners_tell(void);
void lists_glue_list_append(void);
int lists_writes_list_append(GuestRange *, int);
void sub_000E8600(void);
void classes_glue_construct_234abc(void);
int leaves_writes_ecx_2c(GuestRange *, int);

void sub_00031BF0(void);
void lists_glue_construct_owner_list8(void);
void sub_00035760(void);
void classes_glue_construct_owner_12(void);
int classes_writes_ecx_12x(GuestRange *, int);
void sub_0004F6B0(void);
void arrays_glue_select_keyed16(void);
int arrays_writes_ecx_10_4(GuestRange *, int);
void sub_000D09B0(void);
void handles_glue_slot_2789b0_from_handle(void);
void sub_00107960(void);
void leaves_glue_material_block(void);
void sub_00164B50(void);
void nodes_glue_construct_23a2d8(void);
int nodes_writes_ecx_64(GuestRange *, int);
void sub_000CE5C0(void);
void arrays_glue_store_in_free_slot(void);
int arrays_writes_store_in_free_slot(GuestRange *, int);
void sub_000B9AA0(void);
void memory_glue_strcmp_b9aa0(void);
void sub_000F8D40(void); void lists_glue_screen_list_and_size_make(void); int lists_writes_screen_list_and_size_make(GuestRange *, int);
void sub_000FA240(void); void lists_glue_scene_node_at_path(void);
void sub_000F8CF0(void);
void sub_0006D560(void); void lists_glue_marked_object_release(void);
void sub_00061920(void); void lists_glue_pooled_lists_destroy(void); int lists_writes_pooled_lists_destroy(GuestRange *, int);
void sub_00105400(void); void lists_glue_held_object_list_erase(void); int lists_writes_decline(GuestRange *, int);
void lists_glue_list_erase_range(void);
int lists_writes_list_erase_range(GuestRange *, int);
void sub_000B9690(void);
void arrays_glue_array_at_offset(void);
void sub_000C0330(void);
void leaves_glue_get_pair_60(void);
int leaves_writes_arg0_32(GuestRange *, int);
void sub_00093C90(void);
void classes_glue_construct_owner_scale(void);
int classes_writes_ecx_11(GuestRange *, int);
void sub_000CFE90(void);
void sub_0010BEB0(void); void timing_glue_targets_retarget_now(void); int timing_writes_targets_retarget_now(GuestRange *, int);
void sub_000594A0(void); void timing_glue_held_targets_set(void); int timing_writes_held_targets_set(GuestRange *, int);
void sub_0010BF40(void); void timing_glue_targets_bias(void); int timing_writes_targets_bias(GuestRange *, int);
void sub_0010EA10(void); void rng_glue_random_triple_set(void); int rng_writes_random_triple_set(GuestRange *, int);
void sub_0010C140(void); void timing_glue_targets_emit(void); int timing_writes_targets_emit(GuestRange *, int);
void sub_0011ADD0(void); void timing_glue_emitter_entry(void); int timing_writes_emitter_entry(GuestRange *, int);
void sub_0011CE20(void); void timing_glue_emit_chain_push(void); int timing_writes_emit_chain_push(GuestRange *, int);
void timing_glue_retarget(void);
void sub_000CFF00(void); void timing_glue_loop_time_set(void); int timing_writes_loop_time_set(GuestRange *, int);
void sub_00082340(void); void timing_glue_time_since_stamp(void);
int timing_writes_retarget(GuestRange *, int);
void sub_000C39E0(void);
void leaves_glue_sub_delta(void);
int leaves_writes_ecx_c_16(GuestRange *, int);
void sub_000D3C80(void);
void classes_glue_construct_23360c(void);
int classes_writes_ecx_81(GuestRange *, int);
void sub_000B9170(void);
void lists_glue_on_chain_c(void);
void sub_000C2750(void);
void leaves_glue_set_2c_ec(void);
int leaves_writes_set_2c_ec(GuestRange *, int);
void sub_000C28D0(void);
void geometry_glue_inverse_scale(void);
int leaves_writes_ecx_e0_16(GuestRange *, int);

void sub_000C8680(void);
void geometry_glue_scale_block_c8680(void);
int geometry_writes_scale_block_c8680(GuestRange *, int);
void sub_000FBF40(void); void lists_glue_scripted_members_destroy(void);
void sub_000FBF90(void);
void sub_000FBE50(void); void lists_glue_intrusive_list_delete_range(void);
void lists_glue_list_move_to_head(void);
int lists_writes_list_move_to_head(GuestRange *, int);
void sub_000B9350(void);
void nodes_glue_construct_23109c(void);
int leaves_writes_ecx_28b(GuestRange *, int);
void sub_000BB0F0(void);
void arrays_glue_clear_dword_60(void);
int arrays_writes_clear_dword_60(GuestRange *, int);
void sub_000DA800(void);
void memory_glue_block_usable_size(void);
void sub_000E63C0(void);
void sub_000E6A90(void); void handles_glue_owner_textures_ask(void);
void sub_000E6790(void); void handles_glue_texture_handle_alloc(void);
void sub_000E6770(void); void handles_glue_texture_data_ready(void);
void handles_glue_handle_alloc(void);
int handles_writes_handle_alloc(GuestRange *, int);
void sub_0010EDC0(void);
void geometry_glue_angle_gap(void);
void sub_000D99E0(void);
void memory_glue_span_absorb(void);
void sub_000C8210(void);
void geometry_glue_scale_rows_by_x(void);

void sub_0011D260(void);
void classes_glue_construct_236b94(void);
int classes_writes_ecx_41(GuestRange *, int);
void sub_000D9A10(void);
void memory_glue_pick_8_or_c(void);
void sub_000FA450(void);
void classes_glue_construct_fa450(void);
int classes_writes_ecx_70(GuestRange *, int);
void sub_000B9B90(void);
void memory_glue_strlen_b9b90(void);
void sub_00117FD0(void);
void lists_glue_list_append_out(void);
int lists_writes_list_append_out(GuestRange *, int);
void sub_000C2280(void);
void leaves_glue_attach_source_c0(void);
int leaves_writes_attach_source_c0(GuestRange *, int);
void sub_000AB300(void);
void ids_glue_is_one_of_four_ids_c(void);
void sub_000C7970(void);
void leaves_glue_layout_desc(void);
void sub_00121C70(void);
void classes_glue_construct_236fa8(void);
void sub_000B9BF0(void);
void memory_glue_memset_b9bf0(void);
int memory_writes_memset_b9bf0(GuestRange *, int);
void sub_0007DED0(void);
void arrays_glue_set_rec70_10(void);
int arrays_writes_set_rec70_10(GuestRange *, int);
void sub_0003A4B0(void);
void classes_glue_construct_228a40(void);
int leaves_writes_ecx_12c(GuestRange *, int);
void sub_0003A4F0(void);
void classes_glue_construct_228a50(void);
void sub_0003A320(void);
void classes_glue_construct_226f44(void);
void sub_00087F30(void);
void sub_000C0660(void);
void nodes_glue_construct_231b10(void);
int nodes_writes_ecx_8c(GuestRange *, int);
void sub_0004B120(void);
void leaves_glue_set_vec_4b120(void);
int leaves_writes_set_vec_4b120(GuestRange *, int);
void sub_000C05D0(void);
void nodes_glue_construct_2315f0(void);
int nodes_writes_construct_2315f0(GuestRange *, int);

void sub_0011EEA0(void);
void classes_glue_reset_114b(void);
void sub_00070840(void);
void lists_glue_list_60_find(void);
void sub_000D7CB0(void);
void geometry_glue_cubic_d7cb0(void);
void sub_0005BE40(void); void geometry_glue_tween_advance(void); int geometry_writes_tween_advance(GuestRange *, int);
void sub_001A8760(void); void matrix_glue_point_behind_plane(void); int matrix_writes_point_behind_plane(GuestRange *, int);
void sub_00171E80(void); void matrix_glue_plane_narrow_interval(void); int matrix_writes_plane_narrow_interval(GuestRange *, int);
void sub_001A7800(void); void view_glue_pair_record_build(void); int view_writes_pair_record_build(GuestRange *, int);
void sub_001A8050(void); void view_glue_pair_record_weighted(void); int view_writes_pair_record_weighted(GuestRange *, int);
void sub_0016B350(void); void view_glue_mode_mix_vector(void); int view_writes_mode_mix_vector(GuestRange *, int);
void sub_000162A0(void); void vecmath_glue_vec4_conjugate_over_length_sq(void); int vecmath_writes_vec4_parts(GuestRange *, int);
void sub_00167AB0(void); void matrix_glue_segment_closest_point(void); int matrix_writes_segment_closest_point(GuestRange *, int);
void sub_00167EA0(void); void matrix_glue_triangle_basis_matrix(void); int matrix_writes_triangle_basis_matrix(GuestRange *, int);
void sub_0005BDE0(void); void geometry_glue_smoothed_value_set(void); int geometry_writes_smoothed_value_set(GuestRange *, int);
void sub_0011E430(void); void classes_glue_pool_move_first(void); int classes_writes_pool_move_first(GuestRange *, int);
void sub_000FEFB0(void); void lists_glue_controllers_make(void);
void sub_000FEF00(void); void lists_glue_record_by_key(void);
void sub_0007E570(void); void abilities_glue_controller_query(void);
void sub_000E6020(void); void handles_glue_owner_set_ready_value(void); int handles_writes_owner_set_ready_value(GuestRange *, int);
void sub_000F0580(void); void handles_glue_owner_list_set_ready_value(void); int handles_writes_owner_list_set_ready_value(GuestRange *, int);
void sub_000F0600(void); void handles_glue_owner_list_textures_ask(void);
void sub_000F0660(void); void handles_glue_optional_owner_list_set_ready_value(void); int handles_writes_optional_owner_list_set_ready_value(GuestRange *, int);
void sub_000F0D10(void); void handles_glue_mesh_owners_ready(void); int handles_writes_mesh_owners_ready(GuestRange *, int);
void sub_000F0DD0(void); void handles_glue_mesh_textures_ask(void);
void sub_000E6E20(void); void handles_glue_patch_owners_ready(void); int handles_writes_patch_owners_ready(GuestRange *, int);
void sub_000E6ED0(void); void handles_glue_patch_textures_ask(void);
void sub_000CE830(void); void containers_glue_probe_table_value(void);
void sub_000F9350(void); void containers_glue_pair_set_sync_direction(void); int containers_writes_pair_set_sync_direction(GuestRange *, int);
void sub_00061E10(void); void containers_glue_state_sync_pairs(void);
void sub_00061F50(void); void containers_glue_owner_state_set(void);
void sub_00062240(void); void containers_glue_owner_state_ask_2(void);
void sub_00062030(void); void containers_glue_owner_state_ask_2_or_0(void);
void sub_00062020(void); void containers_glue_owner_state_ask_1(void);
void sub_00061FE0(void); void containers_glue_owner_state_ask_1_or_5(void);
void sub_00061FB0(void); void containers_glue_owner_state_ask_4(void);
void sub_00061F30(void); void containers_glue_owner_state_message(void);
void sub_000E1660(void); void view_glue_project_point(void); int view_writes_project_point(GuestRange *, int);
void sub_0005FA40(void); void view_glue_segment_bar_step(void); int view_writes_segment_bar_step(GuestRange *, int);
void sub_00061D90(void); void view_glue_marker_put_over(void);
void sub_00063000(void); void view_glue_hud_present_reticle(void); int view_writes_nothing(GuestRange *, int);
void sub_00063090(void); void view_glue_hud_present_prompt(void);
void sub_00061AB0(void); void view_glue_hud_targets_put_away(void);
void sub_00060CA0(void); void view_glue_round_map_draw_marks(void);
void sub_0006F440(void); void view_glue_hud_condition_shows(void);
void sub_0001E820(void); void arrays_glue_value_key_table_lookup(void); int arrays_writes_value_key_table_lookup(GuestRange *, int);
void sub_00042BF0(void); void arrays_glue_entries_amount_total(void);
void sub_0008A5B0(void); void arrays_glue_keyed_entry12_find(void);
void sub_000FDE20(void); void lists_glue_queue_push_tracked(void); int lists_writes_queue_push_tracked(GuestRange *, int);
void sub_000F86C0(void); void lists_glue_front_end_step(void);
void sub_000FDAC0(void); void lists_glue_queue_deliver_all(void);
void sub_000FFE50(void); void lists_glue_control_state_tell(void);
void sub_000FFD90(void); void lists_glue_control_focus_delete(void);
void sub_000FDEC0(void); void lists_glue_attached_object_change(void); int lists_writes_attached_object_change(GuestRange *, int);
void sub_0006B470(void); void lists_glue_record_list_create(void); int lists_writes_record_list_create(GuestRange *, int);
void sub_0006B650(void); void lists_glue_record_list_destroy(void); int lists_writes_record_list_destroy(GuestRange *, int);
void sub_0006B410(void); void lists_glue_record_ring_insert(void); int lists_writes_record_ring_insert(GuestRange *, int);
void sub_000F9F90(void); void lists_glue_callback_list_append(void); int lists_writes_callback_list_append(GuestRange *, int);
void sub_000F8C40(void); void lists_glue_callback_list_remove(void); int lists_writes_callback_list_remove(GuestRange *, int);
void sub_000FAE50(void); void lists_glue_keyed_record_get(void); int lists_writes_keyed_record_get(GuestRange *, int);
void sub_000EBAD0(void); void containers_glue_qword_array_erase(void); int containers_writes_qword_array_erase(GuestRange *, int);
void sub_0006E2F0(void); void small_glue_stored_compare(void);
void sub_000D6B40(void); void geometry_glue_placed_matrix_set(void); int geometry_writes_placed_matrix(GuestRange *, int);
void sub_000E7BD0(void); void geometry_glue_bounded_body_update(void); int geometry_writes_bounded_body_update(GuestRange *, int);
void sub_0011EFB0(void); void geometry_glue_item_place(void); int geometry_writes_item_place(GuestRange *, int);
void sub_000E79F0(void); void geometry_glue_placeable_start(void); int geometry_writes_placeable_start(GuestRange *, int);
void sub_000FBD60(void);
void sub_000FBD90(void); void lists_glue_part_at_path(void);
void lists_glue_list_44_find_2c(void);
void sub_00021380(void);
void geometry_glue_wrap_21380(void);
void sub_000E33D0(void);
void arrays_glue_hash_insert(void);
int arrays_writes_hash_insert(GuestRange *, int);
void sub_000DB5E0(void);
void leaves_glue_mode16_handlers(void);
int leaves_writes_mode16_handlers(GuestRange *, int);
void sub_0011D740(void);
void sub_0011D6D0(void); void classes_glue_counted_object_finish(void);
void sub_0011D930(void); void classes_glue_prop_event_do(void);
void sub_0011DA00(void); void classes_glue_prop_track_step(void);
void classes_glue_reset_c4(void);
int classes_writes_ecx_c4_16(GuestRange *, int);
void sub_00188840(void);
void nodes_glue_construct_23e03c(void);
int nodes_writes_construct_23e03c(GuestRange *, int);

void sub_000B9C20(void);
void memory_glue_string_starts_with(void);
void sub_000D7870(void);
void geometry_glue_copy_rows3x3(void);
void sub_0011D500(void);
void classes_glue_construct_236bcc(void);
void sub_001163B0(void);
void sub_001171C0(void); void lists_glue_pushing_pool_take(void); int lists_writes_pushing_pool_take(GuestRange *, int);
void sub_001175E0(void); void lists_glue_part_pool_a_take(void); int lists_writes_part_pool_take(GuestRange *, int);
void sub_001176A0(void); void lists_glue_part_pool_b_take(void);
void sub_00118030(void); void lists_glue_placed_object_pool_take(void); int lists_writes_placed_object_pool_take(GuestRange *, int);
void sub_0011A420(void); void lists_glue_source_pool_take(void); int lists_writes_source_pool_take(GuestRange *, int);
void sub_0011CCE0(void); void lists_glue_chain_link_pool_take(void);
void sub_00116770(void); void lists_glue_placed_object_pool_empty(void); int lists_writes_placed_object_pool_empty(GuestRange *, int);
void sub_00116820(void); void lists_glue_source_pool_empty(void); int lists_writes_source_pool_empty(GuestRange *, int);
void sub_001168A0(void); void lists_glue_chain_link_pool_empty(void); int lists_writes_chain_link_pool_empty(GuestRange *, int);
void sub_00117D50(void); void lists_glue_pushing_pool_empty(void); int lists_writes_pushing_pool_empty(GuestRange *, int);
void lists_glue_release_to_free_list(void);
int lists_writes_release_to_free_list(GuestRange *, int);
void sub_00116B50(void);
void lists_glue_list_unlink_out(void);
int lists_writes_list_unlink_out(GuestRange *, int);
void sub_000E7AC0(void);
void classes_glue_construct_2348f0(void);
void sub_00146070(void);
void classes_glue_init_empty_sentinel(void);
void sub_000FF340(void);
void arrays_glue_push_rec12(void);
int arrays_writes_push_rec12(GuestRange *, int);
void sub_0002E9D0(void);
void ids_glue_is_one_of_eight_ids(void);

void sub_0007DCD0(void);
void ids_glue_id_bit_22c85c(void);
void sub_000B8830(void);
void geometry_glue_quat_from_axis_angle(void);
void sub_000D9F90(void);
void leaves_glue_nonzero_04(void);
void sub_000DA4A0(void);
void leaves_glue_take_pair_4(void);
int leaves_writes_take_pair_4(GuestRange *, int);
void sub_000DED30(void);
void leaves_glue_mark_by_key_13ac(void);
int leaves_writes_mark_by_key_13ac(GuestRange *, int);
void sub_000FF1C0(void);
void records_glue_record_248_entry12(void);
void sub_001105C0(void);
void leaves_glue_pick_dc_source(void);
int leaves_writes_arg0_dc_4(GuestRange *, int);
void sub_00128B30(void);
void leaves_glue_refresh_pos_2c(void);
int leaves_writes_ecx_2c_12(GuestRange *, int);
void sub_0010D940(void);
void classes_glue_init_sentinel_pair(void);

void sub_00088470(void);
void lists_glue_event_queue_push(void);
int lists_writes_event_queue_push(GuestRange *, int);
void sub_001165F0(void);
void lists_glue_release_to_free_list_140(void);
int lists_writes_release_140(GuestRange *, int);
void sub_0011E4D0(void); void lists_glue_index_slot_link_newest(void); int lists_writes_index_slot_link_newest(GuestRange *, int);
void sub_00116710(void);
void sub_00116AF0(void); void lists_glue_release_object_by_kind(void); int lists_writes_release_object_by_kind(GuestRange *, int);
void sub_00116A90(void); void lists_glue_release_object_by_hash(void); int lists_writes_release_object_by_hash(GuestRange *, int);
void sub_001169E0(void); void lists_glue_release_object_by_name(void); int lists_writes_release_object_by_name(GuestRange *, int);
void sub_0005A4F0(void); void objects_glue_object_check_gate(void);
void lists_glue_release_to_free_list_08(void);
int lists_writes_release_08(GuestRange *, int);
void sub_0008DC70(void);
void ids_glue_is_ee6c29ec_or_55546bf7(void);
void sub_000D1D80(void);
void timing_glue_set_masked_floats(void);
int timing_writes_ecx_8dc_32(GuestRange *, int);
void sub_001024F0(void);
void leaves_glue_rewind_1024f0(void);
int leaves_writes_ecx_24(GuestRange *, int);
void sub_00116530(void);
void sub_00116410(void); void lists_glue_release_to_free_list_120(void); int lists_writes_release_120(GuestRange *, int);
void sub_00116B80(void); void lists_glue_effect_group_take(void);
void sub_00116E20(void); void lists_glue_quad_stream_take(void);
void sub_00116F20(void); void lists_glue_solid_stream_take(void);
void sub_00117810(void); void lists_glue_long_emitter_pool_empty(void);
void sub_00117760(void); void lists_glue_effect_group_pool_empty(void);
void sub_001178A0(void); void lists_glue_figure_emitter_pool_empty(void);
void sub_00117950(void); void lists_glue_bone_emitter_pool_empty(void);
void sub_00117C10(void); void lists_glue_turned_stream_pool_empty(void);
void sub_00117CC0(void); void lists_glue_pushing_at_pool_empty(void);
void sub_00116D40(void); void lists_glue_bone_emitter_pool_take(void); int lists_writes_bone_emitter_pool_take(GuestRange *, int);
void sub_00117330(void); void lists_glue_effect_stream_of_kind(void);
void sub_001173B0(void); void lists_glue_effect_pushing_make(void);
void sub_00116270(void); void lists_glue_effect_grid_make(void);
void sub_00116920(void); void lists_glue_effect_manager_close(void);
void sub_00117A00(void); void lists_glue_short_emitter_pool_empty(void);
void lists_glue_release_to_free_list_44(void);
int lists_writes_release_44(GuestRange *, int);
void sub_000605F0(void);
void classes_glue_construct_from7(void);
void sub_000FA2F0(void);
void leaves_glue_msg_flag_20(void);
int leaves_writes_msg_flag_20(GuestRange *, int);

void sub_00118000(void);
void lists_glue_list_find_node(void);
int leaves_writes_arg0_4(GuestRange *, int);
void sub_0012C060(void);
void classes_glue_construct_2377c8(void);
int classes_writes_ecx_4c(GuestRange *, int);
void sub_00018FB0(void);
void leaves_glue_set_bit_d0(void);
int leaves_writes_ecx_d0_4(GuestRange *, int);
void sub_0006B730(void);
void ids_glue_recognise_id_6b730(void);
int ids_writes_ecx_4_8(GuestRange *, int);
void sub_00043370(void);
void ids_glue_is_one_of_three_ids_b(void);
void sub_00067450(void);
void classes_glue_init_67450(void);
int classes_writes_ecx_34(GuestRange *, int);
void sub_0010DB90(void);
void vertex_glue_vertex_part_end(void);
void sub_00131540(void);
void leaves_glue_set_5c_mirror(void);
int leaves_writes_set_5c_mirror(GuestRange *, int);
void sub_0018CB80(void);
void classes_glue_init_18cb80(void);
int classes_writes_ecx_59(GuestRange *, int);

void sub_0001A790(void);
void classes_glue_construct_from4(void);
int classes_writes_ecx_44(GuestRange *, int);
void sub_0006AD10(void);
void lists_glue_list_push_pooled(void);
int lists_writes_list_push_pooled(GuestRange *, int);
void sub_0010DC10(void); void vertex_glue_vertex_part_end3(void);
void sub_0010DBD0(void);
void vertex_glue_vertex_part_end2(void);
void sub_00112E90(void);
void leaves_glue_set_14_if_changed(void);
void sub_0004C060(void);
void globals_glue_global_25fcec_chain(void);
void sub_000C0B00(void);
void leaves_glue_copy_30_c0(void);
int leaves_writes_arg0_30_90(GuestRange *, int);
void sub_000C6AE0(void);
void nodes_glue_construct_2320d8(void);
void sub_000D0960(void);
void handles_glue_slot_2789b0_claim(void);
int handles_writes_slot_2789b0_claim(GuestRange *, int);
void sub_000D7F40(void);
void sub_000D8C60(void); void geometry_glue_spline_path_setup(void); int geometry_writes_spline_path(GuestRange *, int);
void sub_000D7E20(void); void geometry_glue_cubic3_at(void); int geometry_writes_cubic3_at(GuestRange *, int);
void sub_000D7CD0(void); void geometry_glue_cubic3_segment_setup(void); int geometry_writes_cubic3(GuestRange *, int);
void geometry_glue_cubic_segment_setup(void);
int leaves_writes_ecx_18b(GuestRange *, int);

void sub_0011C080(void);
void timing_glue_timed_state_start(void);
int timing_writes_ecx_10_15(GuestRange *, int);
void sub_0012C120(void);
void ids_glue_is_b56127fa_or_ffee9e41(void);
void sub_00133220(void);
void leaves_glue_refresh_34(void);
int leaves_writes_ecx_34_16(GuestRange *, int);
void sub_00181050(void);
void nodes_glue_construct_23d758(void);
int nodes_writes_construct_23d758(GuestRange *, int);
void sub_0010DAC0(void);
void vertex_glue_vertex_size(void);
void sub_00122720(void);
void globals_glue_flag_2867f4_clear(void);
void sub_00139960(void);
void leaves_glue_attach_child_244(void);
int leaves_writes_attach_child_244(GuestRange *, int);
void sub_00042B70(void);
void leaves_glue_sum_records_a8(void);
void sub_000889F0(void);
void ids_glue_is_one_of_five_ids_c(void);

void sub_00097B30(void);
void leaves_glue_attach_source_2c(void);
int leaves_writes_ecx_2c_11(GuestRange *, int);
void sub_000CE870(void);
void arrays_glue_count_used_3404(void);
void sub_000E0BB0(void);
void geometry_glue_project_linear(void);
int geometry_writes_arg1_8(GuestRange *, int);
void sub_000FD750(void); void lists_glue_message_queue_make(void); int lists_writes_message_queue_make(GuestRange *, int);
void sub_000FD7A0(void);
void lists_glue_list_drop_last(void);
int lists_writes_list_drop_last(GuestRange *, int);
void sub_000FF3C0(void);
void sub_000FFC60(void); void records_glue_lua_vibration_state_switch(void); int records_writes_lua_vibration_state_switch(GuestRange *, int);
void sub_00100960(void); void records_glue_lua_records_switch(void); int records_writes_lua_records_switch(GuestRange *, int);
void records_glue_set_flag_4_record(void);
int records_writes_set_flag_4_record(GuestRange *, int);
void sub_001046D0(void);
void leaves_glue_field_0_a0(void);
void sub_0003C350(void);
void lists_glue_construct_228b88(void);
void sub_0005AC90(void);
void classes_glue_init_six_pairs(void);
void sub_00088430(void);
void lists_glue_construct_slots32(void);
int lists_writes_ecx_218(GuestRange *, int);

void sub_000A9E60(void);
void classes_glue_construct_2302d0(void);
int classes_writes_ecx_3c_b(GuestRange *, int);
void sub_000B73D0(void);
void nodes_glue_construct_230e90(void);
int nodes_writes_ecx_20b(GuestRange *, int);
void sub_000B8CE0(void);
void sub_00181490(void); void objects_glue_construct_buffered_object(void); int objects_writes_construct_buffered_object(GuestRange *, int);
void leaves_glue_set_8_c(void);
void sub_000C6480(void);
void nodes_glue_construct_2320c8(void);
void sub_000D1DC0(void);
void timing_glue_retarget_masked(void);
int timing_writes_ecx_91c_a0(GuestRange *, int);
void sub_000D9C00(void);
void arrays_glue_table_250b28_at(void);
void sub_000DABA0(void);
void leaves_glue_exchange_18(void);
int leaves_writes_ecx_18_4(GuestRange *, int);
void sub_0010BC50(void);
void geometry_glue_mat34_to_mat44(void);
int geometry_writes_ecx_40(GuestRange *, int);
void sub_0010E490(void);
void lists_glue_pool_ccc_take(void);
int lists_writes_pool_ccc_take(GuestRange *, int);
void sub_00113920(void);
void leaves_glue_set_pair_0(void);
void sub_00114530(void);
void classes_glue_init_minus2_pair(void);
void sub_00117420(void);
void lists_glue_list_erase_pooled(void);
int lists_writes_list_erase_pooled(GuestRange *, int);
void sub_0012FB20(void);
void arrays_glue_lookup_paired_48(void);
void sub_00165540(void);
void nodes_glue_copy_construct_23a35c(void);
int nodes_writes_copy_construct_23a35c(GuestRange *, int);
void sub_0016AEB0(void);
void classes_glue_reset_16aeb0(void);
int classes_writes_ecx_24_35(GuestRange *, int);
void sub_000381C0(void);
void classes_glue_construct_228a30_copy(void);
int classes_writes_ecx_1c(GuestRange *, int);
void sub_0003A410(void);
void classes_glue_construct_228a30(void);

void sub_00052F00(void);
void leaves_glue_flag_4c_8_bit10(void);
void sub_00059530(void);
void leaves_glue_flags_10_update(void);
int leaves_writes_ecx_10_4b(GuestRange *, int);
void sub_0005AEA0(void);
void arrays_glue_array8_erase(void);
int arrays_writes_array8_erase(GuestRange *, int);
void sub_000824D0(void);
void classes_glue_construct_22d5e8(void);
int classes_writes_ecx_6c(GuestRange *, int);
void sub_00088590(void);
void lists_glue_event_queue_mark(void);
int lists_writes_event_queue_mark(GuestRange *, int);
void sub_0008B3A0(void);
void lists_glue_fixed_pools_init(void);
int lists_writes_ecx_3a40_4c(GuestRange *, int);
void sub_00096930(void);
void sub_00095700(void); void arrays_glue_sorted_words_find(void);
void arrays_glue_bsearch_u32(void);
void sub_00097C00(void);
void sub_00097BF0(void); void leaves_glue_set_flag_37(void);
void leaves_glue_clear_34_37(void);
int leaves_writes_ecx_34_4(GuestRange *, int);
void sub_000B9660(void);
void arrays_glue_first_nonzero_index(void);
void sub_000BB6E0(void);
void leaves_glue_set_vec4_e0(void);
void sub_000D7610(void);
void globals_glue_exchange_250a5c_44(void);
int globals_writes_exchange_250a5c_44(GuestRange *, int);
void sub_000D81F0(void);
void globals_glue_global_250a9c_edge(void);
void sub_000D94E0(void);
void lists_glue_teardown_23389c(void);
int lists_writes_teardown_23389c(GuestRange *, int);
void sub_000E7930(void); void classes_glue_class_234f9c_create_a(void); int classes_writes_class_234f9c_create(GuestRange *, int);
void sub_000F5AA0(void); void classes_glue_class_234f9c_create_b(void);
void sub_000E7810(void);
void sub_000E7830(void); void classes_glue_destroy_23417c(void); int classes_writes_destroy_23417c(GuestRange *, int);
void sub_000E50D0(void); void classes_glue_delete_23417c(void); int classes_writes_delete_23417c(GuestRange *, int);
void sub_000E6A50(void); void classes_glue_drawn_state_copy(void);
void sub_000E22D0(void); void classes_glue_skin_state_copy(void);
void sub_000E6A70(void); void classes_glue_drawn_state_delete(void);
void sub_000E1C40(void); void classes_glue_skin_state_delete(void);
void sub_000E0C90(void); void classes_glue_class_2348f0_delete(void);
void sub_000E97A0(void); void classes_glue_destroy_234cbc(void); int classes_writes_destroy_234cbc(GuestRange *, int);
void sub_000E9780(void); void classes_glue_delete_234cbc(void); int classes_writes_delete_234cbc(GuestRange *, int);
void classes_glue_construct_23417c(void);
void sub_000FF110(void);
void sub_000F8580(void); void records_glue_controllers_start(void); int records_writes_decline(GuestRange *, int);
void sub_000FF430(void); void records_glue_controllers_open_close(void);
void sub_001009B0(void); void widgets_glue_script_controller_connected(void); int widgets_writes_script_controller_read(GuestRange *, int);
void sub_00100A60(void); void widgets_glue_script_controller_button(void);
void sub_00100AC0(void); void widgets_glue_script_controller_axis(void);
void sub_00100B20(void); void widgets_glue_script_controller_motor(void); int widgets_writes_script_controller_motor(GuestRange *, int);
void sub_00100C10(void); void widgets_glue_script_controller_quiet(void); int widgets_writes_script_controller_quiet(GuestRange *, int);
void sub_00100940(void); void widgets_glue_script_access_clear(void); int widgets_writes_script_access_clear(GuestRange *, int);
void sub_00100B80(void); void widgets_glue_script_access_set(void); int widgets_writes_script_access_set(GuestRange *, int);
void sub_00100BD0(void); void widgets_glue_script_access_get(void); int widgets_writes_script_access_get(GuestRange *, int);
void records_glue_record_248_has_8(void);
void sub_00163BA0(void);
void nodes_glue_construct_23a1f8(void);
int nodes_writes_construct_23a1f8(GuestRange *, int);

void sub_0017BEC0(void);
void geometry_glue_twiddle_table(void);
int geometry_writes_twiddle_table(GuestRange *, int);
void sub_00017EA0(void);
void geometry_glue_clamp_17ea0(void);
void sub_0001E7E0(void);
void leaves_glue_clear_bit2_entries(void);
int leaves_writes_clear_bit2_entries(GuestRange *, int);
void sub_0004C0B0(void);
void classes_glue_construct_4c0b0(void);
int classes_writes_ecx_54(GuestRange *, int);
void sub_0004EC30(void);
void classes_glue_construct_owner_1d(void);
int classes_writes_ecx_1d(GuestRange *, int);
void sub_0004F590(void);
void leaves_glue_float_30_34_or_default(void);
void sub_000508B0(void);
void leaves_glue_flag_4c_8_bit0(void);
void sub_00050920(void);
void leaves_glue_flag_4c_8_bit2(void);
void sub_0005AC50(void);
void sub_0005AF90(void); void timing_glue_level_set(void); int timing_writes_level_set(GuestRange *, int);
void sub_0005B490(void); void timing_glue_levels_allow(void);
void sub_0005B820(void); void timing_glue_level_add(void); int timing_writes_level_add(GuestRange *, int);
void sub_0005B900(void); void timing_glue_level_keeper_construct(void); int timing_writes_level_keeper_construct(GuestRange *, int);
void sub_0005B9A0(void); void timing_glue_level_keeper_delete(void); int timing_writes_level_keeper_delete(GuestRange *, int);
void sub_0005B6F0(void); void timing_glue_level_step(void); int timing_writes_decline(GuestRange *, int);
void sub_000598E0(void); void timing_glue_power_store_step(void);
void timing_glue_progress_60_58(void);

void sub_0005AC70(void);
void leaves_glue_set_14_18(void);
int leaves_writes_ecx_14_8(GuestRange *, int);
void sub_0005AC80(void);
void leaves_glue_set_1c_20(void);
int leaves_writes_ecx_1c_8(GuestRange *, int);
void sub_00063D90(void);
void leaves_glue_broadcast_to_children(void);
int leaves_writes_broadcast_to_children(GuestRange *, int);
void sub_0006ACC0(void);
void globals_glue_active_44_of_2487a8(void);
void sub_000899E0(void);
void classes_glue_construct_22e980(void);
void sub_0009D2B0(void);
void classes_glue_init_9d2b0(void);
int classes_writes_ecx_14(GuestRange *, int);
void sub_000A6FA0(void);
void classes_glue_construct_vec3_tag(void);
void sub_000C0BE0(void);
void nodes_glue_construct_231b98(void);
void sub_000D8380(void);
void classes_glue_init_d8380(void);
void sub_000D9B30(void);
void globals_glue_global_250b00_bit0(void);
int globals_writes_global_250b00_30(GuestRange *, int);
void sub_000D9B50(void);
void globals_glue_global_250b00_bit1(void);
void sub_000D9BD0(void);
void globals_glue_global_250b00_byte34(void);
int globals_writes_global_250b00_34(GuestRange *, int);
void sub_000DAB00(void);
void classes_glue_reset_233a40(void);
void sub_000F8230(void);
void globals_glue_select_285d18(void);
int globals_writes_select_285d18(GuestRange *, int);
void sub_0010DA70(void);
void vertex_glue_vertex_size_9(void);
void sub_00113EC0(void);
void geometry_glue_max_4_8(void);
void sub_00135E80(void);
void timing_glue_counter_28_next(void);
int timing_writes_ecx_28_1(GuestRange *, int);
void sub_0009E0A0(void); void timing_glue_activity_stamp_get(void); int timing_writes_activity_stamp(GuestRange *, int);
void sub_00136170(void);
void nodes_glue_construct_238094(void);
int nodes_writes_ecx_29(GuestRange *, int);

void sub_00121CF0(void); void lists_glue_entry_list_sort_ascending(void); int lists_writes_entry_list_sort_ascending(GuestRange *, int);

void sub_000C8400(void); void matrix_glue_sphere_mass_properties(void); int matrix_writes_sphere_mass_properties(GuestRange *, int);
void sub_000C8540(void); void matrix_glue_inertia_remove_point_mass(void);
void sub_000C85E0(void); void matrix_glue_inertia_add_point_mass(void); int matrix_writes_inertia_add_point_mass(GuestRange *, int);
void sub_000C8E20(void); void matrix_glue_solids_combine(void); int matrix_writes_solids_combine(GuestRange *, int);

void sub_000CCF10(void); void vecmath_glue_pack_four_12bit(void); int vecmath_writes_pack_four_12bit(GuestRange *, int);

void sub_001A3400(void); void vecmath_glue_colour_ramp_fill(void); int vecmath_writes_colour_ramp_fill(GuestRange *, int);
void sub_001A3500(void); void vecmath_glue_colour_ramp_construct(void); int vecmath_writes_colour_ramp_construct(GuestRange *, int);
void sub_000B0C40(void); void vecmath_glue_probe_closeness_score(void); int vecmath_writes_probe_closeness_score(GuestRange *, int);

void sub_001708C0(void); void hull_glue_nearest_face(void); int small_writes_none(GuestRange *, int);

void sub_001721D0(void); void hull_glue_walk(void); int hull_writes_walk(GuestRange *, int);

void sub_000D7AA0(void); void matrix_glue_quat_from_rotation_matrix_sse(void); int matrix_writes_quat_from_rotation_matrix(GuestRange *, int);

void sub_000D71B0(void); void vecmath_glue_sphere_merge(void); int vecmath_writes_sphere_merge(GuestRange *, int);

void sub_00012080(void); void small_glue_float_20(void); int small_writes_none(GuestRange *, int);

void sub_00012000(void); void small_glue_float_6c_scaled(void); int small_writes_none(GuestRange *, int);

void sub_00043430(void); void small_glue_game_one(void); int small_writes_none(GuestRange *, int);
void sub_00043410(void); void small_glue_linked_float_43410(void);
void sub_00042630(void); void small_glue_part_address_34(void);
void sub_00042640(void); void small_glue_part_float_54(void);
void sub_00052050(void); void small_glue_mover_float_2a0(void);

void sub_000B80F0(void); void matrix_glue_sphere_bounds(void); int matrix_writes_sphere_bounds(GuestRange *, int);

void sub_000C0900(void); void matrix_glue_body_set_position(void); int matrix_writes_body_set_position(GuestRange *, int);

void sub_000C09A0(void); void matrix_glue_body_set_orientation(void); int matrix_writes_body_set_orientation(GuestRange *, int);
void sub_000C0950(void); void matrix_glue_body_set_translation(void); int matrix_writes_body_set_translation(GuestRange *, int);

void sub_00011B10(void); void small_glue_set_position_in_world(void); int small_writes_set_position_in_world(GuestRange *, int);

void sub_000F3010(void); void contact_glue_apply(void); int contact_writes_apply(GuestRange *, int);
void sub_0005D910(void); void contact_glue_tell_side(void); int contact_writes_tell_side(GuestRange *, int);
void sub_00134810(void); void contact_glue_relative_speed(void); int contact_writes_relative_speed(GuestRange *, int);
void sub_0007D660(void); void contact_glue_array_open_gap(void); int contact_writes_array_open_gap(GuestRange *, int);
void sub_00133FB0(void); void contact_glue_array_close_gap(void); int contact_writes_array_close_gap(GuestRange *, int);
void sub_0005E060(void); void contact_glue_listener_flush(void);
void sub_0005E430(void); void contact_glue_listener_tell_later(void);
void sub_00063BF0(void); void contact_glue_touch_list_try(void);
void sub_00064380(void); void contact_glue_touch_chain_try(void);
void sub_00064DA0(void); void contact_glue_touch_world_try(void);
void sub_00064020(void); void contact_glue_view_sweep_follow_camera(void); int contact_writes_view_sweep_follow_camera(GuestRange *, int);
void sub_00063A70(void); void contact_glue_view_sweep_choose_kinds(void); int contact_writes_view_sweep_choose_kinds(GuestRange *, int);
void sub_00065B50(void); void contact_glue_view_sweep_touch(void);
void sub_0005DD10(void); void contact_glue_contact_exchange(void);
void sub_001088D0(void); void contact_glue_send(void); int contact_writes_send(GuestRange *, int);
void sub_0007ECF0(void); void contact_glue_player_show_contact(void);
void sub_000876C0(void); void contact_glue_prop_show_contact(void);
void sub_00087770(void); void contact_glue_prop_contact_ended(void);
void sub_001098E0(void); void contact_glue_hit_object_clear(void); int contact_writes_hit_object_clear(GuestRange *, int);
void sub_00109870(void); void contact_glue_hit_object_take(void); int contact_writes_hit_object_take(GuestRange *, int);
void sub_001685B0(void); void contact_glue_manifold_has_point(void); int contact_writes_manifold_has_point(GuestRange *, int);
void sub_0012BBB0(void); void contact_glue_walk_look_at_surfaces(void); int contact_writes_walk_look_at_surfaces(GuestRange *, int);
void sub_000C0270(void); void contact_glue_box_phantom_set_bounds(void);
void sub_000C0350(void); void contact_glue_box_phantom_cast_ray(void);
void sub_000C61E0(void); void contact_glue_overlap_ended(void);
void sub_000C6160(void); void contact_glue_overlap_begun(void); int contact_writes_decline(GuestRange *, int);
void sub_000C44E0(void); void contact_glue_sleep_group_step(void); int contact_writes_sleep_group_step(GuestRange *, int);
void sub_000C5D50(void); void contact_glue_group_tell_woke(void);
void sub_000C5E30(void); void contact_glue_group_tell_asleep(void);
void sub_001320A0(void); void contact_glue_simulation_step(void);
void sub_000C5410(void); void contact_glue_step_pairs_collide(void);
void sub_000BB970(void); void contact_glue_shared_object_list_drop(void);
void sub_000BDF70(void); void contact_glue_step_pairs_merge(void); int contact_writes_step_pairs_merge(GuestRange *, int);
void sub_000BD600(void); void contact_glue_world_action_add(void);
void sub_000BC780(void); void contact_glue_world_constraint_add(void);
void sub_000BC110(void); void contact_glue_world_constraint_take_out(void);
void sub_000BC040(void); void contact_glue_world_body_take_out(void);
void sub_000BAF70(void); void contact_glue_body_activate(void);
void sub_000B9010(void); void contact_glue_block_table_object_destroy(void);
void sub_000B90C0(void); void contact_glue_block_table_object_make(void);
void sub_000B9D40(void); void contact_glue_text_print(void);
void sub_000BA160(void); void contact_glue_body_set_turning(void);
void sub_000BA240(void); void contact_glue_body_set_sleeper(void);
void sub_000BA4F0(void); void contact_glue_engine_motion_make(void);
void sub_000BB290(void); void contact_glue_engine_thing_destroy(void);
void sub_000BBA40(void); void contact_glue_world_cast(void);
void sub_000BBDA0(void); void contact_glue_shape_part_delete(void);
void sub_000BBDD0(void); void contact_glue_world_set_up_meetings(void);
void sub_000BCEE0(void); void contact_glue_overlap_listener_note(void);
void sub_000BD700(void); void contact_glue_world_add_phantom(void);
void sub_000BD830(void); void contact_glue_world_remove_phantom(void);
void sub_000BD950(void); void contact_glue_world_split_groups(void);
void sub_000BE260(void); void contact_glue_world_join_groups(void);
void sub_000BF900(void); void contact_glue_world_set_filter(void);
void sub_000C4D50(void); void contact_glue_group_change_pairs(void);
void sub_000C6500(void); void contact_glue_contact_pair_add_point(void);
void sub_000C6800(void); void contact_glue_contact_pair_remove_point(void);
void sub_000C6D40(void); void contact_glue_contact_pair_make(void);
void sub_000C71B0(void); void contact_glue_phantom_move(void);
void sub_000C7370(void); void contact_glue_sleeper_settings_construct(void); int contact_writes_sleeper_settings_construct(GuestRange *, int);
void sub_000C74A0(void); void contact_glue_constraints_solve(void);
void sub_000C7D40(void); void contact_glue_constraint_destroy(void);
void sub_001246A0(void); void contact_glue_entity_add_torque(void);
void sub_00126150(void); void contact_glue_entity_add_impulse(void);
void sub_0012BFC0(void); void contact_glue_entity_set_position(void);
void sub_0012C010(void); void contact_glue_entity_set_orientation(void);
void sub_0012C670(void); void contact_glue_entity_add_force(void);
void sub_000C6470(void); void contact_glue_pair_taker_leave(void);
void sub_000C3A90(void); void contact_glue_island_constraint_left(void);
void sub_000C3B20(void); void contact_glue_island_pair_left(void);
void sub_000C4750(void); void contact_glue_island_pair_entered(void);
void sub_000C7870(void); void contact_glue_contact_point_remove(void);
void sub_000C68F0(void); void contact_glue_body_contact_take_points(void);
void sub_000C5530(void); void contact_glue_island_find_joins(void);
void sub_000C2730(void); void contact_glue_motion_set_mass(void); int contact_writes_motion_set_mass(GuestRange *, int);
void sub_000C2770(void); void contact_glue_motion_add_force(void); int contact_writes_motion_force(GuestRange *, int);
void sub_000C0AC0(void); void contact_glue_motion_apply_impulse(void); int contact_writes_motion_velocity(GuestRange *, int);
void sub_000BA130(void); void contact_glue_body_mass(void);
void sub_001329E0(void); void contact_glue_entity_body_release(void);
void sub_00124870(void); void contact_glue_stand_in_set_mass(void);
void sub_00124820(void); void contact_glue_stand_in_drop_bodies(void);
void sub_00124EE0(void); void contact_glue_stand_in_destroy(void);
void sub_00124A70(void); void contact_glue_stand_in_set_filter_group(void);
void sub_00124AA0(void); void contact_glue_stand_in_set_attribute(void);
void sub_00124B30(void); void contact_glue_stand_in_set_attribute_2(void);
void sub_00125020(void); void contact_glue_stand_in_set_velocity(void);
void sub_00128A40(void); void contact_glue_box_body_destroy(void);
void sub_00128A90(void); void contact_glue_box_body_shape(void); int contact_writes_box_body_shape(GuestRange *, int);
void sub_00128DE0(void); void contact_glue_phantom_body_touches(void);
void sub_00128E60(void); void contact_glue_phantom_body_release(void);
void sub_00128F50(void); void contact_glue_phantom_body_set_in_world(void);
void sub_0012A970(void); void contact_glue_body_make_from_shape(void);
void sub_0012A9A0(void); void contact_glue_body_make_from_shape_with_classes(void);
void sub_00129930(void); void contact_glue_phantom_body_construct(void); int contact_writes_phantom_body_construct(GuestRange *, int);
void sub_00128950(void); void contact_glue_box_body_construct(void); int contact_writes_box_body_construct(GuestRange *, int);
void sub_001289F0(void); void contact_glue_box_body_construct_from(void);
void sub_00134A10(void); void contact_glue_sphere_body_construct(void); int contact_writes_sphere_body_construct(GuestRange *, int);
void sub_001314C0(void); void contact_glue_capsule_body_construct(void); int contact_writes_capsule_body_construct(GuestRange *, int);
void sub_00135110(void); void contact_glue_cornered_body_construct(void); int contact_writes_cornered_body_construct(GuestRange *, int);
void sub_00129A40(void); void contact_glue_phantom_body_destroy(void);
void sub_0007D390(void); void contact_glue_place_test_body_construct(void); int contact_writes_place_test_body_construct(GuestRange *, int);
void sub_00131600(void); void contact_glue_capsule_body_delete(void);
void sub_00128FB0(void); void contact_glue_phantom_body_set_position(void);
void sub_00129100(void); void contact_glue_phantom_body_set_orientation(void);
void sub_0012A7E0(void); void contact_glue_phantom_body_make(void);
void sub_0012AAB0(void); void contact_glue_body_set_filter_named(void);
void sub_0012AAE0(void); void contact_glue_body_set_filter_parts(void);
void sub_0012B3D0(void); void contact_glue_proxy_move_to(void);
void sub_0012B690(void); void contact_glue_proxy_set_owner_layer(void);
void sub_0012C4E0(void); void contact_glue_entity_body_mass(void);
void sub_000755B0(void); void contact_glue_entity_wake_and_set_velocity(void);
void sub_0012C6F0(void); void contact_glue_limb_destroy(void);
void sub_0012C790(void); void contact_glue_limb_push(void);
void sub_0012C9E0(void); void contact_glue_limb_move_to(void);
void sub_0012CC50(void); void contact_glue_limb_turn_to(void);
void sub_0012CE60(void); void contact_glue_limb_set_entity(void);
void sub_0012C340(void); void contact_glue_limb_note_position(void); int contact_writes_limb_note_position(GuestRange *, int);
void sub_0012C480(void); void contact_glue_limb_orientation(void); int contact_writes_limb_orientation(GuestRange *, int);
void sub_0012CE10(void); void contact_glue_limb_note_orientation(void); int contact_writes_limb_note_orientation(GuestRange *, int);
void sub_0012C530(void); void contact_glue_limb_set_entity_4c(void); int contact_writes_limb_set_entity_4c(GuestRange *, int);
void sub_0012C550(void); void contact_glue_limb_set_entity_50(void); int contact_writes_limb_set_entity_50(GuestRange *, int);
void sub_0012C650(void); void contact_glue_limb_set_contact_wait(void); int contact_writes_limb_set_contact_wait(GuestRange *, int);
void sub_0012C570(void); void contact_glue_limb_motion_set_14(void); int contact_writes_limb_motion_set_14(GuestRange *, int);
void sub_0012C5B0(void); void contact_glue_limb_motion_set_18(void); int contact_writes_limb_motion_set_18(GuestRange *, int);
void sub_00135A70(void); void contact_glue_held_limb_motion_set_14(void); int contact_writes_held_limb_motion_set_14(GuestRange *, int);
void sub_00135A80(void); void contact_glue_held_limb_motion_set_18(void); int contact_writes_held_limb_motion_set_18(GuestRange *, int);
void sub_0012C190(void); void contact_glue_limb_set_mass(void);
void sub_0012CF70(void); void contact_glue_limb_set_velocity(void);
void sub_0012D0D0(void); void contact_glue_limb_set_spin(void);
void sub_0012D230(void); void contact_glue_limb_add_torque(void);
void sub_0012C890(void); void contact_glue_limb_drive_to_position(void);
void sub_00132E20(void); void contact_glue_limb_drive_to_turn(void);
void sub_00135190(void); void contact_glue_held_limb_set_mass(void);
void sub_00135670(void); void contact_glue_one_body_set_owner(void);
void sub_0012D3D0(void); void contact_glue_limb_constraint_count(void);
void sub_0012E960(void); void contact_glue_ragdoll_set_owner_layer(void);
void sub_0012EE90(void); void ragdoll_glue_plain_set_position(void);
void sub_0012EF10(void); void ragdoll_glue_plain_set_orientation(void);
void sub_0012F7D0(void); void ragdoll_glue_set_velocity(void);
void sub_0012F890(void); void ragdoll_glue_set_spin(void);
void sub_0012EE70(void); void contact_glue_ragdoll_is_in_world(void);
void sub_0012EC20(void); void contact_glue_ragdoll_set_filter_group(void);
void sub_0012F950(void); void ragdoll_glue_set_entity_4c(void); int ragdoll_writes_set_entity_4c(GuestRange *, int);
void sub_0012F8F0(void); void ragdoll_glue_set_entity_50(void); int ragdoll_writes_set_entity_50(GuestRange *, int);
void sub_0012F9B0(void); void ragdoll_glue_set_motion_14(void); int ragdoll_writes_set_motion_14(GuestRange *, int);
void sub_0012FA10(void); void ragdoll_glue_set_motion_18(void); int ragdoll_writes_set_motion_18(GuestRange *, int);
void sub_0012F770(void); void ragdoll_glue_velocity(void);
void sub_0012F830(void); void ragdoll_glue_spin(void);
void sub_001267B0(void); void ragdoll_glue_set_mass(void);
void sub_00126840(void); void ragdoll_glue_set_in_world(void);
void sub_0012EC80(void); void ragdoll_glue_full_set_in_world(void);
void sub_001300A0(void); void ragdoll_glue_set_joint_value(void);
void sub_00130100(void); void ragdoll_glue_all_limbs_answer(void); int ragdoll_writes_all_limbs_answer(GuestRange *, int);
void sub_00127140(void); void ragdoll_glue_bone_parents_construct(void); int ragdoll_writes_bone_parents_construct(GuestRange *, int);
void sub_00127860(void); void ragdoll_glue_bone_parents_assign(void); int ragdoll_writes_decline(GuestRange *, int);
void sub_001278F0(void); void ragdoll_glue_pose_mapper_assign(void);
void sub_001276F0(void); void ragdoll_glue_bone_pose_assign(void);
void sub_00127B80(void); void ragdoll_glue_short_lived_pose_construct(void); int ragdoll_writes_short_lived_pose_construct(GuestRange *, int);
void sub_00127BF0(void); void ragdoll_glue_short_lived_pose_destroy(void); int ragdoll_writes_short_lived_pose_destroy(GuestRange *, int);
void sub_00126190(void); void ragdoll_glue_put_owner_back(void);
void sub_001266A0(void); void ragdoll_glue_set_position(void);
void sub_00126720(void); void ragdoll_glue_set_orientation(void);
void sub_00126C10(void); void ragdoll_glue_hear_contact(void);
void sub_001261E0(void); void ragdoll_glue_limb_pose(void);
void sub_001261F0(void); void ragdoll_glue_bones_to_limbs(void);
void sub_00126200(void); void ragdoll_glue_limbs_to_bones(void);
void sub_00126210(void); void ragdoll_glue_position(void); int ragdoll_writes_position(GuestRange *, int);
void sub_00126230(void); void ragdoll_glue_orientation(void); int ragdoll_writes_orientation(GuestRange *, int);
void sub_00126300(void); void ragdoll_glue_owner_place(void); int ragdoll_writes_owner_place(GuestRange *, int);
void sub_00126410(void); void ragdoll_glue_pose_to_bones(void); int ragdoll_writes_pose_to_bones(GuestRange *, int);
void sub_00126EF0(void); void ragdoll_glue_pose_from_bones(void); int ragdoll_writes_pose_from_bones(GuestRange *, int);
void sub_00127790(void); void ragdoll_glue_find_corrections(void);
void sub_00128040(void); void ragdoll_glue_make_maps(void);
void sub_00130650(void); void ragdoll_glue_limbed_ragdoll_construct(void);
void sub_0012D960(void); void ragdoll_glue_saved_simulation_read(void);
void sub_00127260(void); void ragdoll_glue_construct(void);
void sub_001287A0(void); void ragdoll_glue_set_owner(void);
void sub_001337D0(void); void ragdoll_glue_reset_pulls(void); int ragdoll_writes_reset_pulls(GuestRange *, int);
void sub_00133900(void); void ragdoll_glue_enter_state(void);
void sub_001339E0(void); void ragdoll_glue_leave_state(void);
void sub_001338D0(void); void ragdoll_glue_pulled_start(void);
void sub_001338E0(void); void ragdoll_glue_set_pull_rate(void); int ragdoll_writes_set_pull_rate(GuestRange *, int);
void sub_001339F0(void); void ragdoll_glue_make_motor(void);
void sub_00133B70(void); void ragdoll_glue_pulled_follow(void);
void sub_0012E630(void); void ragdoll_glue_boned_follow(void);
void sub_0012D7F0(void); void ragdoll_glue_is_made(void); int ragdoll_writes_none(GuestRange *, int);
void sub_0012FE80(void); void ragdoll_glue_has_entity(void);
void sub_00130D80(void); void ragdoll_glue_from_file(void);
void sub_00135520(void); void ragdoll_glue_one_body_follow(void);
void sub_00135BF0(void); void ragdoll_glue_one_body_from_file(void);
void sub_00135690(void); void ragdoll_glue_one_body_is_made(void);
void sub_00135A90(void); void ragdoll_glue_one_body_construct(void);
void sub_00131630(void); void contact_glue_capsule_body_shape(void); int contact_writes_capsule_body_shape(GuestRange *, int);
void sub_00131AE0(void); void contact_glue_simulation_owner_destroy(void);
void sub_00131B50(void); void contact_glue_ragdoll_table_open(void);
void sub_00132180(void); void contact_glue_ragdoll_keeper_delete(void);
void sub_00132150(void); void contact_glue_ragdoll_keeper_make(void);
void sub_001324F0(void); void contact_glue_body_make_with_classes(void);
void sub_00132770(void); void contact_glue_entity_body_place(void); int contact_writes_entity_body_place(GuestRange *, int);
void sub_00132E90(void); void contact_glue_entity_body_put_at(void);
void sub_00132F60(void); void contact_glue_entity_body_move_to(void);
void sub_00133100(void); void contact_glue_entity_body_set_orientation(void);
void sub_00133180(void); void contact_glue_entity_body_turn_to(void);
void sub_00132B00(void); void contact_glue_shape_pair_make(void); int contact_writes_shape_pair_make(GuestRange *, int);
void sub_00133270(void); void contact_glue_entity_body_destroy(void);
void sub_00133E50(void); void contact_glue_contact_list_release(void);
void sub_001346F0(void); void contact_glue_contact_list_destroy(void);
void sub_00134920(void); void contact_glue_contact_event_fill(void); int contact_writes_contact_event_fill(GuestRange *, int);
void sub_00134510(void); void contact_glue_contact_point_heard(void); int contact_writes_contact_point_heard(GuestRange *, int);
void sub_00132100(void); void contact_glue_simulation_gravity(void); int contact_writes_simulation_gravity(GuestRange *, int);
void sub_00134A80(void); void contact_glue_sphere_body_shape(void); int contact_writes_sphere_body_shape(GuestRange *, int);
void sub_0012B2F0(void); void contact_glue_proxy_step(void);
void sub_0012B4F0(void); void contact_glue_proxies_met(void);
void sub_0018A4F0(void); void contact_glue_simulated_proxy_shape(void);
void sub_0012B610(void); void contact_glue_proxy_set_in_world(void);
void sub_0012B6C0(void); void contact_glue_proxy_construct(void); int contact_writes_proxy_construct(GuestRange *, int);
void sub_0012B890(void); void contact_glue_proxy_destroy(void);
void sub_00124E40(void); void contact_glue_character_stand_in_construct(void); int contact_writes_character_stand_in_construct(GuestRange *, int);
void sub_00134FB0(void); void contact_glue_cornered_body_shape(void); int contact_writes_cornered_body_shape(GuestRange *, int);
void sub_000B85F0(void); void contact_glue_sphere_shape_copy(void); int contact_writes_sphere_body_shape(GuestRange *, int);
void sub_000B8510(void); void contact_glue_capsule_shape_copy(void); int contact_writes_capsule_body_shape(GuestRange *, int);
void sub_00135A20(void); void contact_glue_limb_stand_in_set_velocity(void);
void sub_00135A40(void); void contact_glue_limb_stand_in_set_spin(void);
void sub_00136CD0(void); void contact_glue_character_body_clear(void);
void sub_00136600(void); void contact_glue_thing_body_delete(void);
void sub_00136D40(void); void contact_glue_character_body_delete(void);
void sub_00136F10(void); void contact_glue_compound_body_add_shape(void);
void sub_00136DF0(void); void contact_glue_compound_body_shape(void);
void sub_00137640(void); void contact_glue_stand_in_base_construct(void); int contact_writes_stand_in_base_construct(GuestRange *, int);
void sub_00138B80(void); void contact_glue_shape_list_word_store(void); int contact_writes_shape_list_word_store(GuestRange *, int);
void sub_00136470(void); void contact_glue_mesh_body_shape(void);
void sub_0012AFE0(void); void contact_glue_compound_add_box(void);
void sub_001319A0(void); void contact_glue_compound_add_sphere(void);
void sub_00134C70(void); void contact_glue_compound_add_capsule(void);
void sub_000C0290(void); void contact_glue_phantom_tell_entered(void);
void sub_000C02F0(void); void contact_glue_phantom_tell_left(void);
void sub_000C04C0(void); void contact_glue_box_phantom_object_left(void);
void sub_000C0530(void); void contact_glue_box_phantom_object_entered(void);
void sub_000AF690(void); void contact_glue_body_phantom_object_left(void);
void sub_000AF620(void); void contact_glue_body_phantom_object_entered(void);
void sub_000C5890(void); void contact_glue_world_tell_body_added(void);
void sub_000C5F10(void); void contact_glue_world_tell_step_done(void);
void sub_000C5FB0(void); void contact_glue_world_tell_collision_done(void);
void sub_000C5C50(void); void contact_glue_world_tell_contact(void);
void sub_000C3920(void); void contact_glue_body_tell_contact(void);
void sub_000C57B0(void); void contact_glue_world_tell_action_added(void);
void sub_000C5900(void); void contact_glue_world_tell_body_removed(void);
void sub_000C5970(void); void contact_glue_world_tell_phantom_added(void);
void sub_000C59E0(void); void contact_glue_world_tell_phantom_removed(void);
void sub_000C5A50(void); void contact_glue_world_tell_constraint_added(void);
void sub_000C5AC0(void); void contact_glue_world_tell_constraint_removed(void);
void sub_000C7A60(void); void contact_glue_contact_point_add(void);
void sub_000C7D20(void); void contact_glue_constraint_leave_island(void);
void sub_000C6DB0(void); void contact_glue_things_leave_alone(void); int contact_writes_things_leave_alone(GuestRange *, int);
void sub_000C6C90(void); void contact_glue_body_contact_construct(void);
void sub_000C5CE0(void); void contact_glue_world_tell_end(void);
void sub_000C5B30(void); void contact_glue_world_tell_point_added(void);
void sub_000C5BC0(void); void contact_glue_world_tell_point_removed(void);
void sub_000C3840(void); void contact_glue_body_tell_point_added(void);
void sub_000C38B0(void); void contact_glue_body_tell_point_removed(void);
void sub_000C3720(void); void contact_glue_body_tell_destroyed(void);
void sub_000C37B0(void); void contact_glue_body_tell_removed(void);
void sub_00123EE0(void); void contact_glue_swept_mover_fit_phantom(void);
void sub_001242E0(void); void contact_glue_mover_find_hit(void);
void sub_00124460(void); void contact_glue_swept_mover_make_phantom(void);
void sub_0012AC30(void); void contact_glue_shape_hit_user_data(void); int contact_writes_none(GuestRange *, int);
void sub_0012BE00(void); void contact_glue_body_touched(void); int contact_writes_body_touched(GuestRange *, int);
void sub_00157FA0(void); void contact_glue_box_pair_construct(void); int contact_writes_box_pair_construct(GuestRange *, int);
void sub_001686E0(void); void contact_glue_box_axis_direction(void); int contact_writes_box_axis_direction(GuestRange *, int);
void sub_00168830(void); void contact_glue_box_edge_offsets(void); int contact_writes_box_arg0_vector(GuestRange *, int);
void sub_001688F0(void); void contact_glue_box_corner_feature(void); int contact_writes_box_face_feature(GuestRange *, int);
void sub_001689A0(void); void contact_glue_box_contact_on_a(void); int contact_writes_box_contact_point(GuestRange *, int);
void sub_00168BB0(void); void contact_glue_box_contact_on_edges(void);
void sub_00169890(void); void contact_glue_box_deepest_corner(void);
void sub_00169B70(void); void contact_glue_box_edge_axis(void); int contact_writes_box_edge_axis(GuestRange *, int);
void sub_0005E100(void); void contact_glue_bodies_take(void);
void sub_0005E150(void); void contact_glue_bodies_ask_contacts(void);
void sub_0005E360(void); void contact_glue_contact_tell_both(void);
void sub_0005E2E0(void); void contact_glue_contact_tell_both_asking(void);

void sub_00165B50(void); void matrix_glue_triangle_support_point(void); int matrix_writes_triangle_support_point(GuestRange *, int);

void sub_000C1190(void); void matrix_glue_placement_cache_first(void); int matrix_writes_placement_cache_first(GuestRange *, int);
void sub_000C1160(void); void matrix_glue_placement_limits_set(void); int matrix_writes_placement_limits_set(GuestRange *, int);
void sub_000C1130(void); void matrix_glue_placement_limits_get(void); int matrix_writes_placement_limits_get(GuestRange *, int);
void sub_000C1330(void); void matrix_glue_placement_cache_set_tolerance(void); int matrix_writes_placement_cache_set_tolerance(GuestRange *, int);
void sub_000C1400(void); void matrix_glue_placement_cache_construct(void); int matrix_writes_placement_cache_construct(GuestRange *, int);

void sub_000C1260(void); void matrix_glue_placement_cache_second(void); int matrix_writes_placement_cache_second(GuestRange *, int);
void sub_001009A0(void); void small_glue_successor(void); int small_writes_none(GuestRange *, int);
void sub_0011EFA0(void); void small_glue_embedded_block_address(void); int small_writes_none(GuestRange *, int);
void sub_00018A70(void); void arrays_glue_first_slot_flagged(void); int leaves_writes_none(GuestRange *, int);
void sub_0012C630(void); void objects_glue_source_flag_set(void); int objects_writes_none(GuestRange *, int);
void sub_00135660(void); void objects_glue_held_source_flag_set(void);
void sub_000B0DA0(void); void small_glue_saved_pair_set(void); int small_writes_saved_pair_set(GuestRange *, int);
void sub_000D0AA0(void); void small_glue_global_2789ac(void); int small_writes_none(GuestRange *, int);
void sub_00114740(void); void small_glue_cleared_pair_clear(void); int small_writes_cleared_pair(GuestRange *, int);
void sub_0007E6A0(void); void small_glue_flag_15c(void); int small_writes_none(GuestRange *, int);
void sub_000A7450(void); void small_glue_field_84_clear(void); int small_writes_field_84_clear(GuestRange *, int);
void sub_000FC600(void); void vecmath_glue_vec2_lerp_to(void); int vecmath_writes_arg0_vec2(GuestRange *, int);
void sub_000FA330(void); void vecmath_glue_vec4_track_value(void);
void sub_000FA3D0(void); void vecmath_glue_turning_track_advance(void); int vecmath_writes_turning_track_advance(GuestRange *, int);
void sub_00060740(void); void vecmath_glue_vec2_track_value(void);
void sub_00060C10(void); void vecmath_glue_bouncing_track_step(void); int vecmath_writes_bouncing_track_step(GuestRange *, int);
void sub_0006BD10(void); void small_glue_global_24883c_flag(void); int small_writes_none(GuestRange *, int);
void sub_000F8E30(void); void containers_glue_inline_array_pop_back(void); int containers_writes_inline_array_pop_back(GuestRange *, int);
void sub_000FC620(void); void vecmath_glue_vec4_lerp_to(void); int vecmath_writes_arg0_vec4(GuestRange *, int);
void sub_000C3700(void); void classes_glue_init_c3700(void); int classes_writes_init_c3700(GuestRange *, int);
void sub_000C00D0(void); void classes_glue_body_description_init(void); int classes_writes_body_description_init(GuestRange *, int);
void sub_00106040(void); void objects_glue_setup_find_id(void); int objects_writes_setup_find_id(GuestRange *, int);
void sub_000FBC80(void); void small_glue_const_address_2350f8(void); int small_writes_none(GuestRange *, int);
void sub_000CFE10(void); void classes_glue_init_cfe10(void); int classes_writes_init_cfe10(GuestRange *, int);
void sub_000D8210(void); void small_glue_global_250a9c_selected(void); int small_writes_none(GuestRange *, int);
void sub_00121CB0(void); void small_glue_value_04_set(void); int small_writes_value_04_set(GuestRange *, int);
void sub_0015F530(void); void arrays_glue_dword_quicksort(void); int arrays_writes_dword_quicksort(GuestRange *, int);
void sub_000CF340(void); void arrays_glue_quat_keys_allocate(void); int arrays_writes_quat_keys_allocate(GuestRange *, int);
void sub_000CF000(void); void arrays_glue_curve_keys_allocate(void); int arrays_writes_curve_keys_allocate(GuestRange *, int);
void sub_000CF2F0(void); void arrays_glue_vec3_keys_allocate(void); int arrays_writes_vec3_keys_allocate(GuestRange *, int);
void sub_000CC060(void); void arrays_glue_track_entries_allocate(void); int arrays_writes_track_entries_allocate(GuestRange *, int);
void sub_000E7C90(void); void arrays_glue_indexed_entries_allocate(void); int arrays_writes_indexed_entries_allocate(GuestRange *, int);
void sub_00123CC0(void); void classes_glue_object_123cc0_init(void); int classes_writes_object_123cc0_init(GuestRange *, int);
void sub_00123DC0(void); void contact_glue_swept_mover_destroy(void);
void sub_0012A9E0(void); void small_glue_target_field_0c(void); int small_writes_none(GuestRange *, int);
void sub_00038750(void); void arrays_glue_dword_array_clear(void); int arrays_writes_dword_array_clear(GuestRange *, int);
void sub_001210B0(void); void classes_glue_init_1210b0(void); int classes_writes_init_1210b0(GuestRange *, int);
void sub_000BA020(void); void small_glue_word_0a_signed(void); int small_writes_none(GuestRange *, int);
void sub_000BA010(void); void small_glue_word_0a_unsigned(void); int small_writes_none(GuestRange *, int);
void sub_0011BA70(void); void small_glue_target_field_04(void); int small_writes_none(GuestRange *, int);
void sub_000E0110(void); void classes_glue_record_0110_init(void); int classes_writes_record_0110_init(GuestRange *, int);
void sub_000E5830(void); void classes_glue_grid_scene_delete(void);
void sub_000E5950(void); void classes_glue_record_0110_create(void); int classes_writes_record_0110_create(GuestRange *, int);
void sub_000E32E0(void); void classes_glue_class_234308_create(void); int classes_writes_class_234308_create(GuestRange *, int);
void sub_000E0C60(void); void classes_glue_class_23408c_create(void); int classes_writes_class_23408c_create(GuestRange *, int);
void sub_000E95D0(void); void classes_glue_class_234b8c_create(void); int classes_writes_class_234b8c_create(GuestRange *, int);
void sub_000E0CF0(void); void classes_glue_class_2340c8_create(void); int classes_writes_class_2340c8_create(GuestRange *, int);
void sub_000E1240(void); void classes_glue_class_2341e4_create(void); int classes_writes_class_2341e4_create(GuestRange *, int);
void sub_000E1290(void); void classes_glue_class_234220_create(void); int classes_writes_class_234220_create(GuestRange *, int);
void sub_000E9740(void); void classes_glue_class_234cbc_create(void); int classes_writes_class_234cbc_create(GuestRange *, int);
void sub_000E96F0(void); void classes_glue_class_234c8c_create(void); int classes_writes_class_234c8c_create(GuestRange *, int);
void sub_001A2C50(void); void classes_glue_class_2400a4_create(void); int classes_writes_class_2400a4_create(GuestRange *, int);
void sub_00112EA0(void); void small_glue_field_14(void); int small_writes_none(GuestRange *, int);
void sub_000678B0(void); void containers_glue_inline_array56_erase(void); int containers_writes_inline_array56_erase(GuestRange *, int);
void sub_00132040(void); void small_glue_global_286884_field_04(void); int small_writes_none(GuestRange *, int);
void sub_00121810(void); void classes_glue_init_121810(void); int classes_writes_init_121810(GuestRange *, int);
void sub_000C4B20(void); void classes_glue_init_c4b20(void); int classes_writes_init_c4b20(GuestRange *, int);
void sub_0007E490(void); void small_glue_part_plus_owner_sum(void); int small_writes_none(GuestRange *, int);
void sub_00172430(void); void matrix_glue_plane_set_rebuild(void); int matrix_writes_plane_set_rebuild(GuestRange *, int);
void sub_00171160(void); void matrix_glue_search_hull_construct(void); int matrix_writes_search_hull_construct(GuestRange *, int);
void sub_00086540(void); void objects_glue_tint_parts_from_element(void); int objects_writes_tint_parts_from_element(GuestRange *, int);
void sub_000F79E0(void); void geometry_glue_noise_smooth(void); int geometry_writes_noise_smooth(GuestRange *, int);
void sub_000F8040(void); void geometry_glue_spheres_touching_region(void); int geometry_writes_spheres_touching_region(GuestRange *, int);
void sub_00062E30(void); void lists_glue_follow_focus(void); int lists_writes_follow_focus(GuestRange *, int);
void sub_000D2350(void); void sounds_glue_volume_millibels(void); int sounds_writes_volume_millibels(GuestRange *, int);
void sub_000D22D0(void); void sounds_glue_volume_from_millibels(void); int sounds_writes_volume_from_millibels(GuestRange *, int);
void sub_000D2D50(void); void sounds_glue_streamed_sound_goes_on(void); int sounds_writes_decline(GuestRange *, int);
void sub_000D31D0(void); void sounds_glue_streamed_sound_delete(void);
void sub_000D2D30(void); void sounds_glue_streamed_sound_flush(void);
void sub_000D28D0(void); void sounds_glue_buffer_voice_stop(void);
void sub_000D2910(void); void sounds_glue_buffer_voice_is_busy(void);
void sub_000D2940(void); void sounds_glue_buffer_voice_construct(void);
void sub_000D2A10(void); void sounds_glue_buffer_voice_start(void);
void sub_000D2B00(void); void sounds_glue_buffer_voice_update(void);
void sub_000D3030(void); void sounds_glue_stream_voice_update(void);
void sub_000D2BD0(void); void sounds_glue_buffer_voice_delete(void);
void sub_000D2C40(void); void sounds_glue_stream_voice_start(void);
void sub_000D2E70(void); void sounds_glue_stream_voice_construct(void);
void sub_000D0460(void); void sounds_glue_voice_give_back(void);
void sub_000D04C0(void); void sounds_glue_voice_take(void);
void sub_000D3CF0(void); void sounds_glue_placed_zone_holds(void); int sounds_writes_placed_zone_holds(GuestRange *, int);
void sub_000D35D0(void); void sounds_glue_placed_sounds_hear(void);
void sub_000D1770(void); void sounds_glue_scripts_register(void);
void sub_00164070(void); void classes_glue_construct_child_of_parent(void); int classes_writes_construct_child_of_parent(GuestRange *, int);
void sub_001345F0(void); void containers_glue_inline_array56_clear(void); int containers_writes_inline_array56_clear(GuestRange *, int);
void sub_000C22F0(void); void classes_glue_base_vtable_set(void); int classes_writes_base_vtable_set(GuestRange *, int);
void sub_0008B120(void); void containers_glue_sorted_key_value_insert(void); int containers_writes_sorted_value_key_insert(GuestRange *, int);
void sub_0008B230(void); void containers_glue_sorted_pair_insert_unless_empty(void); int containers_writes_sorted_pair_insert_unless_empty(GuestRange *, int);
void sub_0008B260(void); void containers_glue_sorted_record12_upsert(void); int containers_writes_sorted_record12_upsert(GuestRange *, int);
void sub_000980E0(void); void containers_glue_tagged_message_dispatch(void); int containers_writes_tagged_message_dispatch(GuestRange *, int);
void sub_00092EC0(void); void geometry_glue_camera_array_update(void); int geometry_writes_camera_array_update(GuestRange *, int);
void sub_00092DB0(void); void geometry_glue_curved_row_points_lay(void); int geometry_writes_curved_row_points_lay(GuestRange *, int);
void sub_00092D10(void); void geometry_glue_curved_row_curve_set(void); int geometry_writes_curved_row_curve_set(GuestRange *, int);
void sub_0009B740(void); void geometry_glue_camera_ring_update(void); int geometry_writes_camera_ring_update(GuestRange *, int);
void sub_000D7490(void); void matrix_glue_block60_build(void); int matrix_writes_block60_build(GuestRange *, int);

void sub_000C0EC0(void); void matrix_glue_body_step_wide(void); int matrix_writes_body_step(GuestRange *, int);
void sub_000C1000(void); void matrix_glue_body_step(void); int matrix_writes_body_step(GuestRange *, int);
void sub_001A65D0(void); void matrix_glue_capsule_world_bounds_variant(void);
void sub_001A6210(void); void clipping_glue_convex_clip_segment(void); int clipping_writes_convex_clip_segment(GuestRange *, int);
void sub_000B71E0(void); void clipping_glue_box_clip_segment(void); int clipping_writes_convex_clip_segment(GuestRange *, int);
void sub_000B8130(void); void clipping_glue_sphere_clip_segment(void); int clipping_writes_sphere_clip_segment(GuestRange *, int);
void sub_000B74B0(void); void clipping_glue_convex_cast_ray(void); int clipping_writes_convex_cast_ray(GuestRange *, int);
void sub_000D6480(void); void matrix_glue_multiply_to_this(void); int matrix_writes_mat4_this(GuestRange *, int);
void sub_000F3710(void); void matrix_glue_attached_part_place(void); int matrix_writes_attached_part_place(GuestRange *, int);
void sub_000F3630(void); void matrix_glue_attached_part_load(void); int matrix_writes_decline(GuestRange *, int);
void sub_0001AFD0(void); void classes_glue_construct_226e60(void); int classes_writes_construct_226e60(GuestRange *, int);
void sub_00011030(void); void classes_glue_array_construct(void);
void sub_0001BEF0(void); void classes_glue_wander_state_construct(void);
void sub_0001F8F0(void); void classes_glue_class_22744c_destroy(void);
void sub_00020F90(void); void classes_glue_station_state_construct(void);
void sub_0001D010(void); void classes_glue_state_227170_construct(void);
void sub_000280B0(void); void classes_glue_state_227de8_construct(void);
void sub_00033250(void); void classes_glue_placed_motion_construct(void);
void sub_00034F60(void); void classes_glue_directed_motion_construct(void);
void sub_000217A0(void); void classes_glue_resource_state_construct(void);
void sub_000221C0(void); void classes_glue_class_22791c_destroy(void);
void sub_00022840(void); void classes_glue_capsule_state_construct(void);
void sub_00025D50(void); void classes_glue_state_227aa8_delete(void);
void sub_00023470(void); void classes_glue_state_227990_delete(void);
void sub_00028300(void); void classes_glue_body_value_state_leave(void);
void sub_000299C0(void); void classes_glue_state_22803c_enter(void);
void sub_000327F0(void); void classes_glue_character_motion_construct(void);
void sub_00034FF0(void); void classes_glue_class_228980_destroy(void); int classes_writes_class_228980_destroy(GuestRange *, int);
void sub_0004BF30(void); void classes_glue_class_229838_destroy(void);
void sub_000CFB60(void); void objects_glue_destroy_232a14(void); int objects_writes_destroy_232a14(GuestRange *, int);
void sub_0008AD10(void); void containers_glue_sorted_pair_table_find(void); int containers_writes_sorted_pair_table_find(GuestRange *, int);
void sub_00094D00(void); void containers_glue_inline_array24_clear(void); int containers_writes_inline_array24_clear(GuestRange *, int);
void sub_0001AF40(void); void containers_glue_destroy_226e60(void); int containers_writes_destroy_226e60(GuestRange *, int);
void sub_000299B0(void); void containers_glue_array_owner_derived_delete(void);
void sub_00028560(void); void containers_glue_state_22803c_delete(void);
void sub_0001C630(void); void containers_glue_state_delete(void); int containers_writes_state_delete(GuestRange *, int);
void sub_0001C260(void); void containers_glue_state_with_part_delete(void); int containers_writes_state_with_part_delete(GuestRange *, int);
void sub_00029480(void); void containers_glue_state_with_part_vtables_delete(void);
void sub_00139470(void); void objects_glue_lua_is_userdata(void); int objects_writes_none(GuestRange *, int);
void sub_001393F0(void); void objects_glue_lua_is_function(void); int objects_writes_none(GuestRange *, int);
void sub_000D7430(void); void geometry_glue_oriented_box_set(void); int geometry_writes_oriented_box_set(GuestRange *, int);
void sub_000AF6C0(void); void geometry_glue_place_and_size(void); int geometry_writes_place_and_size(GuestRange *, int);
void sub_000A9C30(void); void geometry_glue_watch_boxes12_construct(void); int geometry_writes_watch_boxes12_construct(GuestRange *, int);
void sub_000A95B0(void); void geometry_glue_watch_boxes2_construct(void); int geometry_writes_watch_boxes2_construct(GuestRange *, int);
void sub_000D6DA0(void); void geometry_glue_oriented_box_transform(void);
void sub_0005F840(void); void geometry_glue_box_screen_place(void); int geometry_writes_box_screen_place(GuestRange *, int);
void sub_0001EDB0(void); void containers_glue_sorted_value_key_insert(void); int containers_writes_sorted_value_key_insert(GuestRange *, int);
void sub_000AADB0(void); void lod_glue_measure_squared(void); int lod_writes_measure_squared(GuestRange *, int);
void sub_000AB360(void); void lod_glue_placed_wanted(void); int lod_writes_placed_wanted(GuestRange *, int);
void sub_000AB240(void); void lod_glue_placed_put_away(void);
void sub_00032B90(void); void classes_glue_timed_state_advance(void); int classes_writes_timed_state_advance(GuestRange *, int);
void sub_000329C0(void); void classes_glue_timed_state_float_store(void); int classes_writes_timed_state_float_store(GuestRange *, int);
void sub_00035380(void); void classes_glue_steering_take_stock(void);
void sub_000329F0(void); void classes_glue_timed_state_update(void); int classes_writes_decline(GuestRange *, int);
void sub_001363C0(void); void classes_glue_construct_2380c0(void); int classes_writes_construct_2380c0(GuestRange *, int);
void sub_0010D410(void); void classes_glue_attachment_make_solid(void); int classes_writes_attachment_make_solid(GuestRange *, int);
void sub_0010D020(void); void classes_glue_solid_parts_construct(void);
void sub_0010D4D0(void); void classes_glue_solid_parts_make(void);
void sub_00094B20(void); void containers_glue_inline_array24_insert(void); int containers_writes_inline_array24_insert(GuestRange *, int);
void sub_00094750(void); void containers_glue_inline_array24_open_gap(void); int containers_writes_inline_array24_open_gap(GuestRange *, int);
void sub_00136E70(void); void containers_glue_compound_add_part(void); int containers_writes_compound_add_part(GuestRange *, int);
void sub_00094D40(void); void containers_glue_inline_array24_set_named(void); int containers_writes_inline_array24_set_named(GuestRange *, int);
void sub_00094F80(void); void containers_glue_inline_array24_construct_named(void); int containers_writes_name_lists_decline(GuestRange *, int);
void sub_00094BA0(void); void containers_glue_inline_array24_set_only(void); int containers_writes_inline_array24_set_only(GuestRange *, int);
void sub_000D6490(void); void matrix_glue_multiply_in_place(void); int matrix_writes_mat4_this(GuestRange *, int);
void sub_00107E80(void); void objects_glue_helper_value(void); int objects_writes_helper_value(GuestRange *, int);
void sub_0007D600(void); void containers_glue_inline_array56_insert(void); int containers_writes_inline_array56_insert(GuestRange *, int);
void sub_00134620(void); void containers_glue_inline_array56_append(void); int containers_writes_inline_array56_append(GuestRange *, int);
void sub_000AA590(void); void vertex_glue_format_take_over(void); int vertex_writes_format_take_over(GuestRange *, int);
void sub_000AA7B0(void); void vertex_glue_drawable_step(void); int vertex_writes_drawable_step(GuestRange *, int);
void sub_000AA860(void); void vertex_glue_drawable_fade_step(void);
void sub_000AA610(void); void vertex_glue_construct_22ae78(void); int vertex_writes_construct_22ae78(GuestRange *, int);
void sub_000AA740(void); void vertex_glue_resource_drawable_construct(void); int vertex_writes_resource_drawable_construct(GuestRange *, int);
void sub_000A9D80(void); void vertex_glue_object_22ae78_set_fixed(void); int vertex_writes_object_22ae78_set_fixed(GuestRange *, int);
void sub_000AAB60(void); void vertex_glue_following_drawable_take(void); int vertex_writes_following_drawable_take(GuestRange *, int);
void sub_000E2850(void); void objects_glue_part_of_kind(void); int objects_writes_none(GuestRange *, int);
void sub_0011D100(void); void lists_glue_chain_release_to_pool(void); int lists_writes_chain_release_to_pool(GuestRange *, int);
void sub_0011D170(void); void lists_glue_effect_parts_take(void);
void sub_000D6BC0(void); void geometry_glue_oriented_box_corners(void); int geometry_writes_oriented_box_corners(GuestRange *, int);
void sub_00108430(void); void geometry_glue_model_solid_describe(void); int geometry_writes_model_solid_describe(GuestRange *, int);
void sub_00108670(void); void geometry_glue_model_second_box_bounds(void); int geometry_writes_model_box_bounds(GuestRange *, int);
void sub_001087A0(void); void geometry_glue_model_first_box_bounds(void);
void sub_000BB700(void); void small_glue_field_0xc0(void); int small_writes_none(GuestRange *, int);
void sub_000D0A90(void); void objects_glue_object_manager(void); int objects_writes_none(GuestRange *, int);
void sub_000E19B0(void); void small_glue_zero_1arg(void); int small_writes_none(GuestRange *, int);
void sub_000C6FD0(void); void classes_glue_init_c36d0_returning_self(void); int leaves_writes_ecx_18(GuestRange *, int);
void sub_00185290(void); void classes_glue_init_with_transform(void); int classes_writes_init_with_transform(GuestRange *, int);
void sub_000E4F90(void); void classes_glue_named_record_construct(void); int classes_writes_named_record_construct(GuestRange *, int);
void sub_000F3410(void); void classes_glue_level_state_delete(void);
void sub_000F58D0(void); void classes_glue_angle_parameters_construct(void); int classes_writes_angle_parameters_construct(GuestRange *, int);
void sub_000E5010(void); void classes_glue_ten_value_parameters_construct(void); int classes_writes_ten_value_parameters_construct(GuestRange *, int);
void sub_0008ADC0(void); void arrays_glue_keyed_entry12_lookup_second(void); int arrays_writes_keyed_entry12_lookup(GuestRange *, int);
void sub_0007B180(void); void arrays_glue_named_pair_lookup(void); int arrays_writes_named_pair_lookup(GuestRange *, int);
void sub_0007B2C0(void); void arrays_glue_named_flags_total(void); int arrays_writes_named_flags_total(GuestRange *, int);
void sub_0007B380(void); void arrays_glue_named_flags_construct(void); int arrays_writes_named_flags_construct(GuestRange *, int);
void sub_000F8DE0(void); void containers_glue_inline_dword_array_append(void); int containers_writes_inline_dword_array_append(GuestRange *, int);
void sub_0001AAD0(void); void arrays_glue_random_pick_for_key(void); int arrays_writes_random_pick_for_key(GuestRange *, int);
void sub_000CB260(void); void objects_glue_take_value_from_source(void); int objects_writes_take_value_from_source(GuestRange *, int);
void sub_000BA090(void); void matrix_glue_oriented_object_construct(void); int matrix_writes_oriented_object_construct(GuestRange *, int);
void sub_000BA340(void); void matrix_glue_body_radius_update(void);
void sub_000C0CB0(void); void matrix_glue_oriented_object_plain_construct(void); int matrix_writes_oriented_object_plain_construct(GuestRange *, int);
void sub_000C21C0(void); void matrix_glue_oriented_object_231c88_construct(void);
void sub_000C2860(void); void matrix_glue_oriented_object_with_units_construct(void); int matrix_writes_oriented_object_with_units_construct(GuestRange *, int);
void sub_001A99A0(void); void string_table_glue_find(void); int hash_writes_none(GuestRange *, int);
void sub_001A9A20(void); void string_table_glue_lookup(void); int string_table_writes_lookup(GuestRange *, int);
void sub_00188B40(void); void string_table_glue_holder_lookup(void);
void sub_000D7990(void); void matrix_glue_quat_to_rotation_rows(void); int matrix_writes_quat_to_rotation_rows(GuestRange *, int);
void sub_000D6AE0(void); void matrix_glue_placement_set(void); int matrix_writes_placement_set(GuestRange *, int);
void sub_00080E50(void); void objects_glue_clip_for_state(void); int objects_writes_none(GuestRange *, int);
void sub_000A7130(void); void containers_glue_element8_make_room(void); int containers_writes_element8_make_room(GuestRange *, int);
void sub_0009E1A0(void); void containers_glue_tagged20_make_room(void); int containers_writes_tagged20_make_room(GuestRange *, int);
void sub_000923C0(void); void containers_glue_element12_make_room(void); int containers_writes_element12_make_room(GuestRange *, int);
void sub_0010D490(void); void small_glue_true_1arg_10d490(void);
void sub_000E01D0(void); void small_glue_true_2args(void); int small_writes_none(GuestRange *, int);
void sub_000FC330(void); void small_glue_wanted_fraction_set(void); int small_writes_wanted_fraction_set(GuestRange *, int);
void sub_000FF100(void); void small_glue_first_dword(void); int small_writes_none(GuestRange *, int);
void sub_000FF270(void); void small_glue_dword_table_2584f8(void); int small_writes_none(GuestRange *, int);
void sub_00128B10(void); void small_glue_object_field_24(void); int small_writes_none(GuestRange *, int);
void sub_00163D00(void); void small_glue_object_field_24_increment(void); int small_writes_object_field_24_increment(GuestRange *, int);
void sub_00181320(void); void small_glue_object_field_0c(void); int small_writes_none(GuestRange *, int);
void sub_0003A400(void); void small_glue_set_vtable_228a60(void); int small_writes_set_vtable_228a60(GuestRange *, int);
void sub_000C08F0(void); void small_glue_object_field_2c_set(void); int small_writes_object_field_2c_set(GuestRange *, int);
void sub_000D0430(void); void small_glue_object_field_50_set(void); int small_writes_object_field_50_set(GuestRange *, int);
void sub_0004DAB0(void); void small_glue_first_dword_set(void); int small_writes_first_dword_set(GuestRange *, int);
void sub_000D2260(void); void small_glue_two_references_clear(void); int small_writes_two_references_clear(GuestRange *, int);
void sub_001A98A0(void); void string_table_glue_third_array_entry(void); int hash_writes_none(GuestRange *, int);
void sub_001A98C0(void); void string_table_glue_next_used_slot(void); int hash_writes_none(GuestRange *, int);
void sub_000D83A0(void); void memstr_glue_copy_block(void); int memstr_writes_copy_block(GuestRange *, int);
void sub_000D3910(void); void arrays_glue_map_insert_nonzero(void); int arrays_writes_map_insert_nonzero(GuestRange *, int);
void sub_00182AA0(void); void small_glue_target_holder_construct(void); int small_writes_target_holder_construct(GuestRange *, int);
void sub_00094CB0(void); void small_glue_seven_dwords_clear(void); int small_writes_seven_dwords_clear(GuestRange *, int);
void sub_00111AF0(void); void objects_glue_optional_record_copy(void); int objects_writes_optional_record_copy(GuestRange *, int);
void sub_0003BF50(void); void objects_glue_value_commit_or_release(void); int objects_writes_value_commit_or_release(GuestRange *, int);
void sub_000E31B0(void); void hash_glue_contains(void); int hash_writes_none(GuestRange *, int);
void sub_0010DB30(void); void vertex_glue_vertex_part2_end(void); int objects_writes_none(GuestRange *, int);
void sub_0010DD70(void); void vertex_glue_vertex_part6_store(void); int vertex_writes_vertex_part6_store(GuestRange *, int);
void sub_0010DCC0(void); void vertex_glue_format_set_one(void); int vertex_writes_format_set_one(GuestRange *, int);
void sub_000E6340(void); void handles_glue_handle_object_span(void); int handles_writes_handle_object_span(GuestRange *, int);
void sub_000C83B0(void); void matrix_glue_solid_properties_block_reset(void); int matrix_writes_solid_properties_block_reset(GuestRange *, int);
void sub_001139E0(void); void hash_glue_counted_table_erase(void); int hash_writes_counted_table_erase(GuestRange *, int);
void sub_00113960(void); void hash_glue_counted_table_owner_destroy_table(void); int hash_writes_counted_table_owner_destroy_table(GuestRange *, int);
void sub_00119AC0(void); void hash_glue_counted_table_delete_objects(void); int hash_writes_decline(GuestRange *, int);
void sub_001102D0(void); void hash_glue_keyed_objects_remove(void); int hash_writes_keyed_objects_remove(GuestRange *, int);
void sub_00110430(void); void hash_glue_keyed_objects_add(void); int hash_writes_keyed_objects_add(GuestRange *, int);
void sub_0011CC90(void); void hash_glue_table_key_pair_erase(void); int hash_writes_table_key_pair_erase(GuestRange *, int);
void sub_000E2680(void); void lists_glue_link_tree_fix(void); int lists_writes_link_tree_fix(GuestRange *, int);
void sub_00021E10(void); void objects_glue_node_group_set_flag20(void); int objects_writes_node_group_set_flag20(GuestRange *, int);
void sub_00115D00(void); void hash_glue_value_full_probe(void); int hash_writes_none(GuestRange *, int);
void sub_000810F0(void); void arrays_glue_sorted_map_find(void); int arrays_writes_sorted_map_find(GuestRange *, int);
void sub_000811A0(void); void arrays_glue_sorted_map_insert(void); int arrays_writes_sorted_map_insert(GuestRange *, int);
void sub_000F9300(void); void containers_glue_pair_set_add_subtree(void); int containers_writes_pair_set_add_subtree(GuestRange *, int);
void sub_0012AD10(void); void containers_glue_node_first_attribute(void); int small_writes_none(GuestRange *, int);
void sub_00129A90(void); void containers_glue_node_id_remove(void); int containers_writes_node_id_remove(GuestRange *, int);
void sub_0012A790(void); void containers_glue_node_id_add(void); int containers_writes_node_id_add(GuestRange *, int);
void sub_000EBCC0(void); void containers_glue_slot_group_reset(void); int containers_writes_slot_group_reset(GuestRange *, int);
void sub_000EBD40(void); void containers_glue_draw_slot_state_reset(void); int containers_writes_draw_slot_state_reset(GuestRange *, int);
void sub_000CB2C0(void); void objects_glue_object_has_sink_slot(void); int objects_writes_none(GuestRange *, int);
void sub_000E7A30(void); void lists_glue_entry_list_take_chain(void); int lists_writes_entry_list_take_chain(GuestRange *, int);
void sub_000E7B80(void); void lists_glue_chain_holder_empty(void); int lists_writes_chain_holder_empty(GuestRange *, int);
void sub_000E7B30(void); void lists_glue_entry_chain_owner_destroy(void); int lists_writes_entry_chain_owner_destroy(GuestRange *, int);
void sub_000F5B70(void); void lists_glue_entry_chain_owner_delete(void); int lists_writes_entry_chain_owner_delete(GuestRange *, int);
void sub_00113970(void); void hash_glue_key_allocator_next(void); int hash_writes_key_allocator_next(GuestRange *, int);
void sub_0008A540(void); void arrays_glue_sorted_pairs_find(void); int arrays_writes_sorted_map_find(GuestRange *, int);
void sub_000C2A70(void); void matrix_glue_rotated_body_accumulate(void); int matrix_writes_rotated_body_accumulate(GuestRange *, int);
void sub_000C2DE0(void); void matrix_glue_motion_before_solving(void); int matrix_writes_motion_before_solving(GuestRange *, int);
void sub_000C2FA0(void); void matrix_glue_motion_after_solving(void); int matrix_writes_motion_after_solving(GuestRange *, int);
void sub_00163D30(void); void small_glue_byte_swap_record_convert(void); int small_writes_byte_swap_record_convert(GuestRange *, int);
void sub_000F2C30(void); void objects_glue_grid_collect_objects(void); int objects_writes_grid_collect_objects(GuestRange *, int);
void sub_000D9120(void); void lists_glue_chain_radix_sort(void); int lists_writes_chain_radix_sort(GuestRange *, int);
void sub_001720E0(void); void matrix_glue_point_plane_from_points(void); int matrix_writes_point_plane_from_points(GuestRange *, int);

void sub_000E1730(void); void matrix_glue_copy_scaling_3x3(void); int matrix_writes_copy_scaling_3x3(GuestRange *, int);
void sub_00060260(void); void small_glue_field_0x128(void);
void sub_0003C650(void); void small_glue_forward_to_empty_method(void);
void sub_0005A530(void); void small_glue_forward_to_sounds_20(void); int small_writes_forward_to_sounds(GuestRange *, int);
void sub_0005A540(void); void small_glue_forward_to_sounds_24(void);
void sub_001A6380(void); void matrix_glue_world_box_of_extent_and_point(void); int matrix_writes_world_box_of_extent_and_point(GuestRange *, int);
void sub_001A00C0(void); void view_glue_command_append_c9fcfe2a(void); int view_writes_command_append(GuestRange *, int);
void sub_000E9920(void); void camera_glue_view_setup(void); int camera_writes_view_setup(GuestRange *, int);
void sub_000F5790(void); void camera_glue_lens_aim_node(void); int camera_writes_lens_aim_node(GuestRange *, int);
void sub_000F5700(void); void camera_glue_lens_load(void);
void sub_001133E0(void); void camera_glue_effects_apply(void); int camera_writes_decline(GuestRange *, int);
void sub_00111720(void); void camera_glue_managed_camera_construct(void);
void sub_001138E0(void); void camera_glue_effect_add(void); int camera_writes_effect_add(GuestRange *, int);
void sub_00113750(void); void camera_glue_manager_message(void);
void sub_00113200(void); void camera_glue_stop_being_current(void); int camera_writes_stop_being_current(GuestRange *, int);
void sub_001136A0(void); void camera_glue_add(void);
void sub_00113620(void); void camera_glue_manager_destroy(void);
void sub_001135A0(void); void camera_glue_manager_construct(void);
void sub_00113450(void); void camera_glue_functions_register(void);
void sub_00112EB0(void); void camera_glue_lua_get_current(void);
void sub_00113050(void); void camera_glue_lua_set_param(void);
void sub_00113290(void); void camera_glue_lua_attach(void);
void sub_0004C920(void); void camera_follow_glue_state_step(void); int camera_follow_writes_decline(GuestRange *, int);
void sub_0004BFC0(void); void camera_follow_glue_common_camera_construct(void);
void sub_0004CA10(void); void camera_follow_glue_set_param(void);
void sub_0009F490(void); void camera_follow_glue_noted_states_step(void);
void sub_0009F4C0(void); void camera_follow_glue_noted_states_construct(void); int camera_follow_writes_noted_states_construct(GuestRange *, int);
void sub_0009F450(void); void camera_follow_glue_noted_states_message(void);
void sub_0004CBE0(void); void camera_follow_glue_state_ask(void); int camera_follow_writes_state_ask(GuestRange *, int);
void sub_00080880(void); void camera_follow_glue_player_focus(void);
void sub_0008FE60(void); void camera_follow_glue_trailing_camera_snap(void);
void sub_0004C310(void); void camera_follow_glue_target_snap(void); int camera_follow_writes_target(GuestRange *, int);
void sub_0004CC50(void); void camera_follow_glue_restart(void); int camera_follow_writes_restart(GuestRange *, int);
void sub_0004C9C0(void); void camera_follow_glue_message(void);
void sub_00083840(void); void camera_follow_glue_stateful_object_message(void);
void sub_00081860(void); void camera_follow_glue_player_is_slow(void); int camera_follow_writes_none(GuestRange *, int);
void sub_0005C030(void); void camera_follow_glue_spring_near(void); int camera_follow_writes_spring_near(GuestRange *, int);
void sub_00109810(void); void camera_follow_glue_object_part_flag_4(void);
void sub_0004DCB0(void); void camera_follow_glue_as_kind_177f1145(void);
void sub_0004DCD0(void); void camera_follow_glue_as_kind_f90e4ace(void);
void sub_0004C710(void); void camera_follow_glue_reach_step(void);
void sub_0004CF60(void); void camera_follow_glue_place(void); int camera_follow_writes_place(GuestRange *, int);
void sub_0004C4B0(void); void camera_follow_glue_settings_step(void); int camera_follow_writes_camera(GuestRange *, int);
void sub_0004E390(void); void camera_follow_glue_stick_step(void); int camera_follow_writes_control(GuestRange *, int);
void sub_0004DB40(void); void camera_follow_glue_target_note(void); int camera_follow_writes_control_and_argument(GuestRange *, int);
void sub_0004DFA0(void); void camera_follow_glue_target_find(void);
void sub_0004E6A0(void); void camera_follow_glue_target_follow(void);
void sub_0004E960(void); void camera_follow_glue_control_step(void); int camera_follow_writes_control_step(GuestRange *, int);
void sub_0007D570(void); void camera_follow_glue_volume_place(void);
void sub_00129E40(void); void camera_follow_glue_volume_nearest_contact(void);
void sub_0007D520(void); void camera_follow_glue_volume_nearest(void);
void sub_0004D140(void); void camera_follow_glue_common_step(void);
void sub_0004DAC0(void); void camera_follow_glue_control_reset(void);
void sub_0004EAB0(void); void camera_follow_glue_state_follow(void);
void sub_0007B7C0(void); void camera_follow_glue_start_pose(void); int camera_follow_writes_start_pose(GuestRange *, int);
void sub_0007D0B0(void); void camera_follow_glue_machine_camera_construct(void);
void sub_0007B610(void); void camera_follow_glue_subject_camera_construct(void);
void sub_000900F0(void); void camera_follow_glue_other_camera_start(void);
void sub_0004DCF0(void); void camera_follow_glue_state_initial(void);
void sub_0007DDB0(void); void camera_follow_glue_player_heading(void);
void sub_0007E5F0(void); void camera_follow_glue_player_mode_flag_4(void);
void sub_0004D340(void); void camera_follow_glue_state_sunk(void);
void sub_00034F30(void); void camera_follow_glue_angle_positive(void);
void sub_0004D810(void); void camera_follow_glue_state_focus_2(void);
void sub_0004D650(void); void camera_follow_glue_state_focus(void);
void sub_0004D9B0(void); void camera_follow_glue_state_return(void);
void sub_0004BF90(void); void camera_follow_glue_look_at_set(void); int camera_follow_writes_look_at_set(GuestRange *, int);
void sub_0004C120(void); void camera_follow_glue_point_springs_step(void); int camera_follow_writes_point_springs(GuestRange *, int);
void sub_0004E090(void); void camera_follow_glue_state_watch(void);
void sub_0019FE80(void); void view_glue_window_pixels(void); int view_writes_window_pixels(GuestRange *, int);
void sub_000F89A0(void); void view_glue_screen_rect_draw(void);
void sub_000B0F90(void); void view_glue_loose_quads_draw(void);
void sub_0005FF00(void); void view_glue_overlay_draw_if_on(void);
void sub_00060890(void); void view_glue_round_map_mark(void);
void sub_000F70D0(void); void view_glue_nested_draw(void); int view_writes_decline(GuestRange *, int);
void sub_001A02D0(void); void view_glue_window_view_begin(void); int view_writes_window_view_begin(GuestRange *, int);
void sub_00139AF0(void); void vecmath_glue_float_to_integer(void);
void sub_000F31F0(void); void lod_glue_level_ready(void); int lod_writes_decline(GuestRange *, int);
void sub_000F33B0(void); void lod_glue_model_level_ready(void);
void sub_000F3430(void); void lod_glue_level_model_make_state(void);
void sub_000F31A0(void); void lod_glue_level_state_destroy(void);
void sub_000F32D0(void); void lod_glue_level_state_forget_found(void);
void sub_000F3880(void); void lod_glue_level_part_model_construct(void); int lod_writes_level_part_model_construct(GuestRange *, int);
void sub_000F32E0(void); void lod_glue_level_meshes_update_bounds(void); int lod_writes_level_meshes_update_bounds(GuestRange *, int);
void sub_000E23A0(void); void lod_glue_drawn_node_destroy(void);
void sub_000E1A90(void); void lod_glue_nodes_delete(void);
void sub_00086BB0(void); void lod_glue_character_bounds_raise(void); int lod_writes_character_bounds_raise(GuestRange *, int);
void sub_000F30E0(void); void lod_glue_model_level_request(void);
void sub_000E2C90(void); void lod_glue_model_lod_update(void);
void sub_000E5150(void); void lod_glue_pass(void);
void sub_000F2A40(void); void lod_glue_grid_rect_set(void); int lod_writes_grid_rect_set(GuestRange *, int);
void sub_000E8290(void); void lod_glue_fade_plane(void); int lod_writes_fade_plane(GuestRange *, int);
void sub_000F3CD0(void); void lod_glue_camera_plane_in_node(void); int lod_writes_camera_plane_in_node(GuestRange *, int);
void sub_000F6F70(void); void lod_glue_level_model_draw(void);
void sub_000F6E40(void); void lod_glue_model_level_choose(void);
void sub_000E6FD0(void); void draw_glue_transform_add(void); int draw_writes_transform_add(GuestRange *, int);
void sub_000E9E80(void); void draw_glue_fog_colour_set(void); int draw_writes_decline(GuestRange *, int);
void sub_000F7C90(void); void draw_glue_item_light(void); int draw_writes_item_light(GuestRange *, int);
void sub_000EF570(void); void draw_glue_mesh_draw(void); int draw_writes_mesh(GuestRange *, int);
void sub_000EFAD0(void); void draw_glue_mesh_draw_depth(void);
void sub_000EFD40(void); void draw_glue_mesh_draw_tint(void);
void sub_000EF890(void); void draw_glue_mesh_draw_glow(void);
void sub_000EFF80(void); void draw_glue_mesh_item_draw(void); int draw_writes_mesh_item_draw(GuestRange *, int);
void sub_000F6420(void); void draw_glue_scene_draw(void);
void sub_000AFEC0(void); void draw_glue_ambient_effects_step(void); int draw_writes_decline(GuestRange *, int);
void sub_00093480(void); void draw_glue_ribbon_draw(void); int draw_writes_decline(GuestRange *, int);
void sub_000AF8C0(void); void draw_glue_ambient_effects_draw(void); int draw_writes_decline(GuestRange *, int);
void sub_0005CA40(void); void draw_glue_picture_layer_draw(void);
void sub_000EF100(void); void draw_glue_mesh_shadow_draw(void); int draw_writes_mesh_shadow_draw(GuestRange *, int);
void sub_000EDE70(void); void draw_glue_skinned_shadow_draw(void); int draw_writes_skinned_shadow_draw(GuestRange *, int);
void sub_000EE2F0(void); void draw_glue_skin_draw(void); int draw_writes_skin_draw(GuestRange *, int);
void sub_000EE790(void); void draw_glue_skin_draw_depth(void); int draw_writes_skin_draw_depth(GuestRange *, int);
void sub_000EEBC0(void); void draw_glue_skin_item_draw(void); int draw_writes_skin_item_draw(GuestRange *, int);
void sub_000EBFD0(void); void draw_glue_draw_queue_create(void);
void sub_000E1900(void); void draw_glue_pose_matrices_allocate(void);
void sub_000EC4E0(void); void draw_glue_depth_band_fill(void); int draw_writes_depth_band_fill(GuestRange *, int);
void sub_000EA7E0(void); void draw_glue_shadow_volumes_end(void);
void sub_000EA6C0(void); void draw_glue_shadow_volumes_begin(void);
void sub_000E8F30(void); void draw_glue_screen_buffers_create(void);
void sub_000E8DB0(void); void draw_glue_screen_quad_draw(void);
void sub_000EC360(void); void draw_glue_flat_shader_create(void);
void sub_000E86A0(void); void draw_glue_plants_shader_create(void);
void sub_000E6610(void); void draw_glue_material_apply(void);
void sub_000E6150(void); void draw_glue_textures_and_states_start(void);
void sub_000E5870(void); void draw_glue_pixel_shaders_create(void);
void sub_000E0A40(void); void draw_glue_screen_picture_begin(void);
void sub_000E09F0(void); void draw_glue_screen_picture_release(void);
void sub_000E08E0(void); void draw_glue_screen_picture_keep(void);
void sub_000E06F0(void); void draw_glue_screen_device_create(void);
void sub_000E0510(void); void draw_glue_screen_frame_set(void);
void sub_000E03F0(void); void draw_glue_screen_viewport_set(void);
void sub_000E0370(void); void draw_glue_device_unbind(void);
void sub_000E0300(void); void draw_glue_screen_clear(void);
void sub_000F75B0(void); void draw_glue_bone_parts_shadow_draw(void);
void sub_000F7390(void); void draw_glue_bone_parts_draw(void);
void sub_000F72A0(void); void draw_glue_bone_parts_prepare(void);
void sub_000F7340(void); void draw_glue_bone_parts_pass_request(void);
void sub_000E7150(void); void draw_glue_sky_draw(void); int draw_writes_sky_draw(GuestRange *, int);
void sub_000F1B00(void); void draw_glue_particles_draw(void); int draw_writes_particles_draw(GuestRange *, int);
void sub_000F17E0(void); void draw_glue_particles_begin(void);
void sub_000E7970(void); void draw_glue_model_draw_through_other(void);
void sub_000E0C00(void); void draw_glue_picture_finished(void);
void sub_000E9650(void); void draw_glue_picture_draw(void);
void sub_000EA0D0(void); void draw_glue_commands_run(void);
void sub_000F63C0(void); void draw_glue_solids_pool_make(void);
void sub_000F1940(void); void draw_glue_squares_pool_construct(void);
void sub_000EA9C0(void); void draw_glue_shadows_fill(void);
void sub_000E1470(void); void draw_glue_gamma_ramp_set(void);
void sub_000E1220(void); void draw_glue_graphics_finish_all(void);
void sub_000E0F50(void); void draw_glue_picture_start(void);
void sub_000E0590(void); void draw_glue_vertex_shaders_create(void);
void sub_000E86F0(void); void draw_glue_plants_draw(void); int draw_writes_plants_draw(GuestRange *, int);
void sub_000ECA70(void); void draw_glue_ground_draw(void); int draw_writes_ground_draw(GuestRange *, int);
void sub_000ECA10(void); void draw_glue_ground_shader_create(void);
void sub_000ECCC0(void); void draw_glue_water_shader_create(void);
void sub_000ED880(void); void draw_glue_shader_pair_create(void);
void sub_000EDBD0(void); void draw_glue_skin_shaders_create(void);
void sub_000EEE60(void); void draw_glue_mesh_shaders_create(void);
void sub_000F0490(void); void draw_glue_ground_base_load(void);
void sub_000F06D0(void); void draw_glue_ground_buffers_make(void);
void sub_000F09A0(void); void draw_glue_skin_buffers_make(void);
void sub_000E9090(void); void draw_glue_sprite_strip_draw(void); int draw_writes_sprite_strip_draw(GuestRange *, int);
void sub_000E9250(void); void draw_glue_world_strips_draw(void); int draw_writes_world_strips_draw(GuestRange *, int);
void sub_000E8FF0(void); void draw_glue_loose_buffers_begin(void);
void sub_000AD520(void); void draw_glue_streak_draw(void); int draw_writes_streak_draw(GuestRange *, int);
void sub_000ADD60(void); void draw_glue_stalks_draw(void);
void sub_000AD420(void); void draw_glue_stalk_foot_draw(void); int draw_writes_stalk_foot_draw(GuestRange *, int);
void sub_000ADB70(void); void draw_glue_stalk_stem_draw(void); int draw_writes_stalk_stem_draw(GuestRange *, int);
void sub_000AB6E0(void); void draw_glue_insect_draw(void); int draw_writes_insect_draw(GuestRange *, int);
void sub_000AB9C0(void); void draw_glue_swarm_draw(void);
void sub_000EF3B0(void); void view_glue_facing_matrix(void); int view_writes_facing_matrix(GuestRange *, int);
void sub_001A0110(void); void view_glue_command_append_571ff221(void);
void sub_001A0160(void); void view_glue_window_view_end(void); int view_writes_window_view_end(GuestRange *, int);
void sub_00108070(void); void objects_glue_source_element_count(void);
void sub_001080D0(void); void objects_glue_source_element_at(void);
void sub_0007D430(void); void small_glue_forward_to_child_24_has_8(void);
void sub_00144810(void); void memory_glue_array_shift_copy_phases(void); int memory_writes_array_shift_copy_phases(GuestRange *, int);
void sub_000B2197(void); void small_glue_signed_index_bias(void); int small_writes_none(GuestRange *, int);
void sub_0014358B(void); void matrix_glue_multiply_sse_entry(void); int matrix_writes_multiply_sse_entry(GuestRange *, int);
void sub_0013B5A0(void); void small_glue_x87_fprem_reduce(void); int small_writes_none(GuestRange *, int);
void sub_0019FC90(void); void small_glue_range_value_lookup(void); int small_writes_none(GuestRange *, int);
void sub_0013F53C(void); void small_glue_x87_exp2_in_place(void); int small_writes_none(GuestRange *, int);
void sub_0019FC50(void); void small_glue_remove_range_record(void); int small_writes_remove_range_record(GuestRange *, int);
void sub_0019FC00(void); void small_glue_find_record_and_increment(void); int small_writes_find_record_and_increment(GuestRange *, int);
void sub_00081C80(void); void small_glue_special_value_lookup(void); int small_writes_none(GuestRange *, int);
void sub_0019F410(void); void small_glue_weighted_table_value(void); int small_writes_none(GuestRange *, int);
void sub_00197A50(void); void small_glue_linked_float_lookup(void); int small_writes_none(GuestRange *, int);
void sub_00198910(void); void small_glue_accumulate_weighted_value(void); int small_writes_accumulate_weighted_value(GuestRange *, int);
void sub_001913F0(void); void small_glue_append_indexed_value(void); int small_writes_append_indexed_value(GuestRange *, int);
void sub_00190B00(void); void small_glue_remove_span_entry(void); int small_writes_remove_span_entry(GuestRange *, int);
void sub_00197670(void); void small_glue_mix_byte_stream(void);
void sub_00076DA0(void); void small_glue_embedded_child_address(void);
void sub_00076DB0(void); void small_glue_sub_object_70_address(void);
void sub_000FD1D0(void); void hash_glue_table_owner_b0_get_value(void);
void sub_000D7040(void); void geometry_glue_sphere_touches_oriented_box(void);
void sub_0004F540(void); void small_glue_always_false(void);
void sub_000508A0(void); void small_glue_byte_c4(void);
void sub_000508F0(void); void small_glue_linked_flag_bit9_when_run_out(void);
void sub_00029A00(void); void small_glue_field_0x04_word(void);
void sub_000122C0(void); void small_glue_owner_of_sub_bc(void);
void sub_00012050(void); void small_glue_holds_nothing_at_14(void);
void sub_000122D0(void); void small_glue_body_interface_of_owner(void);
void sub_000435D0(void); void small_glue_body_interface_of(void);
void sub_00016F00(void); void small_glue_pedestrian_byte_c5(void);
void sub_00016F10(void); void small_glue_character_mark_is_set(void);
void sub_000174F0(void); void small_glue_pedestrian_class_string(void);
void sub_00018A30(void); void small_glue_character_has_clip_choice(void); int small_writes_character_has_clip_choice(GuestRange *, int);
void sub_00013630(void); void small_glue_checked_reference_holds(void); int small_writes_checked_reference_holds(GuestRange *, int);
void sub_0011AB50(void); void objects_glue_object_group_place(void); int objects_writes_object_group_place(GuestRange *, int);
void sub_0011AA00(void); void objects_glue_part_group_move(void);
void sub_0011AC20(void); void objects_glue_part_group_switch(void);
void sub_0011B720(void); void objects_glue_part_group_take_apart(void);
void sub_0011B560(void); void objects_glue_part_group_start_anew(void);
void sub_0011BE30(void); void objects_glue_effect_group_set(void);
void sub_0011D2C0(void); void objects_glue_part_base_destroy(void);
void sub_0011BA80(void); void objects_glue_resource_user_ask(void);
void sub_0011DD80(void); void objects_glue_class_235f38_destroy(void);
void sub_0011DEB0(void); void objects_glue_object_set_up_from_record(void);
void sub_000922E0(void); void objects_glue_script_spawn_table_make(void); int objects_writes_decline(GuestRange *, int);
void sub_00097560(void); void objects_glue_script_thought_methods_add(void); int objects_writes_decline(GuestRange *, int);
void sub_00095630(void); void objects_glue_script_methods_22f104_add(void); int objects_writes_decline(GuestRange *, int);
void sub_0008DEE0(void); void objects_glue_script_methods_22eea8_add(void); int objects_writes_decline(GuestRange *, int);
void sub_000F4700(void); void geometry_glue_spread_diagonals(void); int geometry_writes_spread_diagonals(GuestRange *, int);
void sub_000F4880(void); void geometry_glue_ripple_height(void); int geometry_writes_ripple_height(GuestRange *, int);
void sub_000F4380(void); void geometry_glue_ripple_update(void); int geometry_writes_ripple_update(GuestRange *, int);
void sub_000AD970(void); void geometry_glue_stalk_push_from(void); int geometry_writes_stalk_push_from(GuestRange *, int);
void sub_000AD790(void); void geometry_glue_stalk_plant(void); int geometry_writes_decline(GuestRange *, int);
void sub_000ADEF0(void); void geometry_glue_stalks_push_from(void); int geometry_writes_stalks_push_from(GuestRange *, int);
void sub_000ABA40(void); void geometry_glue_insect_update(void); int geometry_writes_insect_update(GuestRange *, int);
void sub_000ABDE0(void); void geometry_glue_swarm_update(void);
void sub_000ADC80(void); void geometry_glue_stalk_patch_update(void);
void sub_000ADA70(void); void geometry_glue_stalk_step(void); int geometry_writes_stalk_step(GuestRange *, int);
void sub_0010BCB0(void); void containers_glue_search_table_find(void);
void sub_000740F0(void); void containers_glue_state_range_find(void);
void sub_00074A00(void); void containers_glue_state_machine_ask(void);
void sub_00074530(void); void containers_glue_waiting_states_step_at_once(void);
void sub_00074290(void); void containers_glue_waiting_state_step(void); int containers_writes_waiting_state_step(GuestRange *, int);
void sub_00012040(void); void small_glue_owner_of_sub_98_first_word(void);
void sub_00171F90(void); void hull_glue_search_visible(void); int hull_writes_search_visible(GuestRange *, int);
void sub_001722F0(void); void hull_glue_search_from_face(void);
void sub_00172060(void); void hull_glue_take_faces(void); int hull_writes_take_faces(GuestRange *, int);
void sub_00172360(void); void hull_glue_close_rim(void); int hull_writes_close_rim(GuestRange *, int);
void sub_0001E700(void); void arrays_glue_value_key_table_find(void); int arrays_writes_value_key_table_find(GuestRange *, int);
void sub_000DF010(void); void lists_glue_pool_take_node(void); int lists_writes_pool_take_node(GuestRange *, int);
void sub_0003FE00(void); void small_glue_field_0x08_word(void);
void sub_001361F0(void); void containers_glue_owner_probe_value(void);
void sub_0001ED30(void); void arrays_glue_value_key_table_lower_bound(void); int arrays_writes_value_key_table_lower_bound(GuestRange *, int);
void sub_00110A70(void); void lists_glue_listed_kind_flag_or_absent(void);
void sub_001109F0(void); void lists_glue_listed_kind_finish(void);
void sub_000FFA70(void); void records_glue_record_mark_unlisted_slots(void); int records_writes_record_mark_unlisted_slots(GuestRange *, int);
void sub_000FF090(void); void records_glue_control_pressed_or_repeats(void); int records_writes_decline(GuestRange *, int);
void sub_0008A7D0(void); void containers_glue_sorted_key_lower_bound(void); int containers_writes_sorted_key_lower_bound(GuestRange *, int);
void sub_00115D50(void); void hash_glue_record_acquire_a(void); int hash_writes_record_acquire_a(GuestRange *, int);
void sub_00115DB0(void); void hash_glue_record_acquire_b(void); int hash_writes_record_acquire_b(GuestRange *, int);
void sub_00063E60(void); void hash_glue_keyed_object_is_gone(void); int hash_writes_keyed_object_is_gone(GuestRange *, int);
void sub_00074000(void); void hash_glue_live_object_by_key(void);
void sub_00074030(void); void hash_glue_position_by_key(void);
void sub_000E2630(void); void matrix_glue_placed_tree_update(void); int matrix_writes_placed_tree_update(GuestRange *, int);
void sub_0010DB60(void); void vertex_glue_vertex_first_parts_end(void);
void sub_000FC640(void); void vecmath_glue_timed_track_append(void); int vecmath_writes_timed_track_append(GuestRange *, int);
void sub_001025E0(void); void objects_glue_construct_tuned_object(void); int objects_writes_construct_tuned_object(GuestRange *, int);
void sub_000C81D0(void); void matrix_glue_inertia_rows_add(void); int matrix_writes_inertia_rows_add(GuestRange *, int);
void sub_00107D10(void); void containers_glue_kind_has_table_entries(void);
void sub_00037CC0(void); void arrays_glue_signed_key_table_find_28(void); int arrays_writes_signed_key_table_find(GuestRange *, int);
void sub_00037D40(void); void arrays_glue_signed_key_table_find_16(void);
void sub_0007F370(void); void small_glue_flag_byte_140(void);
void sub_00117310(void); void small_glue_flags_a8_set_10(void); int small_writes_flags_a8(GuestRange *, int);
void sub_000B7360(void); void small_glue_const_minus_1(void);
void sub_000C1730(void); void small_glue_const_2(void);
void sub_000990D0(void); void small_glue_byte_field_34(void);
void sub_0012B880(void); void small_glue_dword_field_18(void);
void sub_000C2850(void); void small_glue_const_0x80(void);
void sub_000CFD30(void); void small_glue_clear_field_4(void); int small_writes_clear_field_4(GuestRange *, int);
void sub_000CFD90(void); void small_glue_construct_232a6c(void); int small_writes_construct_232a6c(GuestRange *, int);
void sub_000DB290(void); void small_glue_record_set_message_slot(void);
void sub_00037DC0(void); void arrays_glue_signed_key_table_find_12(void);
void sub_00037FC0(void); void arrays_glue_signed_key_table_lower_bound_12(void);
void sub_00037F30(void); void arrays_glue_signed_key_table_lower_bound_16(void);
void sub_000CE680(void); void arrays_glue_keyed_slot_set(void); int arrays_writes_keyed_slot_set(GuestRange *, int);
void sub_000AB690(void); void arrays_glue_ring_slot_equal_to(void);
void sub_00134390(void); void containers_glue_inline_ids_add(void); int containers_writes_inline_ids_add(GuestRange *, int);
void sub_00123700(void); void containers_glue_inline_ids_state_update(void); int containers_writes_inline_ids_state_update(GuestRange *, int);
void sub_0008DA50(void); void containers_glue_dword_lists_remove(void); int containers_writes_dword_lists_remove(GuestRange *, int);
void sub_0011B980(void); void classes_glue_reset_11b980(void); int classes_writes_reset_11b980(GuestRange *, int);
void sub_0011B7A0(void); void classes_glue_part_group_construct(void); int classes_writes_part_group_construct(GuestRange *, int);
void sub_000C7BE0(void); void classes_glue_construct_23291c(void); int classes_writes_construct_23291c(GuestRange *, int);
void sub_00102FE0(void); void objects_glue_interval_squeeze(void); int objects_writes_interval_squeeze(GuestRange *, int);
void sub_000E4D50(void); void matrix_glue_object_set_z_axis(void); int matrix_writes_object_set_z_axis(GuestRange *, int);
void sub_000E31E0(void); void hash_glue_table_250ec4_make_room(void); int hash_writes_table_250ec4_make_room(GuestRange *, int);
void sub_000FD050(void); void hash_glue_table_pair_258424_make_room(void); int hash_writes_table_pair_258424_make_room(GuestRange *, int);
void sub_000E36F0(void); void hash_glue_object_maker_prepare(void); int hash_writes_decline(GuestRange *, int);
void sub_000E3590(void); void hash_glue_set_value(void); int hash_writes_set_value(GuestRange *, int);
void sub_000E2FE0(void); void hash_glue_get_nested_value(void); int hash_writes_get_nested_value(GuestRange *, int);
void sub_0011CCD0(void); void small_glue_byte_flag_40_set(void); int small_writes_byte_flag_40(GuestRange *, int);
void sub_00035040(void); void small_glue_byte_flag_7c_clear(void); int small_writes_byte_flag_7c(GuestRange *, int);
void sub_0011C750(void); void small_glue_always_one(void);
void sub_00081850(void); void small_glue_inner_value(void);
void sub_0011D550(void); void small_glue_true_0args(void);
void sub_00107790(void); void small_glue_single_word_message_init(void); int small_writes_single_word_message(GuestRange *, int);
void sub_000DAA10(void); void small_glue_set_vtable_233a08(void);
void sub_00134400(void); void containers_glue_inline_ids_remove(void); int containers_writes_inline_ids_remove(GuestRange *, int);
void sub_001058E0(void); void small_glue_crc_category(void);
void sub_00037E30(void); void containers_glue_keyed_records_find(void); int containers_writes_keyed_records(GuestRange *, int);
void sub_00038050(void); void containers_glue_keyed_records_lower_bound(void);
void sub_000674F0(void); void classes_glue_init_674f0(void); int classes_writes_init_674f0(GuestRange *, int);
void sub_00068220(void); void memory_glue_class_22afa4_destroy(void);
void sub_00068BB0(void); void memory_glue_kept_kinds_step(void);
void sub_00068D10(void); void memory_glue_kept_orders_step(void);
void sub_00068DC0(void); void memory_glue_kept_places_step(void);
void sub_00068A20(void); void memory_glue_class_22afa4_init(void); int memory_writes_class_22afa4_init(GuestRange *, int);
void sub_0009D710(void); void hash_glue_aim_update(void);
void sub_000C9810(void); void matrix_glue_capsule_mass_properties(void);
void sub_000A77F0(void); void hash_glue_target_in_sight(void);
void sub_000CC410(void); void animation_glue_channel_blend_make(void);
void sub_000C4F40(void); void memory_glue_group_search_move(void);
void sub_000C4430(void); void memory_glue_group_step(void);
void sub_000BE910(void); void memory_glue_world_groups_join(void);
void sub_000BD480(void); void memory_glue_world_search_leave(void);
void sub_000BD2C0(void); void memory_glue_world_search_enter(void);
void sub_000BAB10(void); void memory_glue_body_motion_kind_set(void);
void sub_000BA750(void); void memory_glue_body_construct_full(void);
void sub_000C70F0(void); void memory_glue_phantom_destruct(void);
void sub_000C6B60(void); void memory_glue_three_list_object_destruct(void);
void sub_000BB3F0(void); void memory_glue_rigid_body_destruct(void);
void sub_000FDF40(void); void lists_glue_queue_push_message(void); int lists_writes_queue_push_message(GuestRange *, int);
void sub_000DA360(void); void classes_glue_construct_2339c0(void); int classes_writes_construct_2339c0(GuestRange *, int);
void sub_00121A70(void); void classes_glue_init_121a70(void);
void sub_0008AE80(void); void containers_glue_element12_insert(void); int containers_writes_element12_insert(GuestRange *, int);
void sub_0008A850(void); void arrays_glue_keyed_entry12_lower_bound(void); int arrays_writes_keyed_entry12_lower_bound(GuestRange *, int);
void sub_0008B190(void); void arrays_glue_keyed_entry12_add(void); int arrays_writes_keyed_entry12_add(GuestRange *, int);
void sub_0011AAA0(void); void lists_glue_tint_group_set(void); int lists_writes_tint_group_set(GuestRange *, int);
void sub_000BA030(void); void small_glue_element_size(void);
void sub_000E25B0(void); void objects_glue_tree_preorder_next(void); int objects_writes_tree_preorder_next(GuestRange *, int);
void sub_0006E240(void); void small_glue_name_classify(void); int small_writes_name_classify(GuestRange *, int);

/* easy batch (issue: easy 13) */
void sub_000C7330(void); void small_glue_addr_270cd4(void);
void sub_000C6EA0(void); void small_glue_addr_270be4(void);
void sub_000B8410(void); void small_glue_addr_2709ec(void);
void sub_000C72E0(void); void small_glue_empty_class_construct(void);
void sub_000C7820(void); void small_glue_const_11(void);
void sub_000B85E0(void); void small_glue_addr_270a3c(void);
void sub_000B8500(void); void small_glue_addr_270a14(void);
void sub_000AE9B0(void); void small_glue_ready_scale_reset(void); int small_writes_ready_scale(GuestRange *, int);
void sub_000DA390(void); void small_glue_vtable_23399c_set(void);
void sub_000DA180(void); void small_glue_vtable_23399c_set_self(void);
void sub_000D83C0(void); void memstr_glue_copy_forward(void); int memstr_writes_copy_forward(GuestRange *, int);
void sub_000AAD90(void); void objects_glue_variant_pick_field(void); int objects_writes_variant_pick_field(GuestRange *, int);
void sub_000D39A0(void); void objects_glue_init_233594(void); int objects_writes_init_233594(GuestRange *, int);
void sub_000D0160(void); void objects_glue_init_d0160(void); int objects_writes_init_d0160(GuestRange *, int);
void sub_0008C0D0(void); void objects_glue_buffer_grow(void); int objects_writes_buffer_grow(GuestRange *, int);
void sub_0008C110(void); void objects_glue_buffer_empty(void); int objects_writes_buffer_empty(GuestRange *, int);
void sub_00089980(void); void small_glue_retire_global_block(void); int small_writes_retire_global_block(GuestRange *, int);
void sub_0005FF10(void); void objects_glue_refresh_selection(void); int objects_writes_refresh_selection(GuestRange *, int);
void sub_0009E0D0(void); void arrays_glue_records_drop_between(void); int arrays_writes_records_drop_between(GuestRange *, int);
void sub_0008AEF0(void); void arrays_glue_record72_insert(void); int arrays_writes_record72_insert(GuestRange *, int);
void sub_0008B2D0(void); void arrays_glue_second_table_store(void); int arrays_writes_second_table_store(GuestRange *, int);
void sub_0008B340(void); void arrays_glue_text_table_store(void); int arrays_writes_text_table_store(GuestRange *, int);
void sub_0008B090(void); void arrays_glue_text_table_remove(void); int arrays_writes_text_table_remove(GuestRange *, int);
void sub_0008B440(void); void arrays_glue_value_tables_destroy(void); int arrays_writes_value_tables_destroy(GuestRange *, int);
void sub_0008B530(void); void arrays_glue_value_tables_load(void); int arrays_writes_value_tables_load(GuestRange *, int);
void sub_000660E0(void); void containers_glue_bucket_find(void); int containers_writes_bucket_find(GuestRange *, int);
void sub_0002EAA0(void); void containers_glue_bucket_find24(void);
void sub_00069170(void); void containers_glue_name_flags_apply(void); int containers_writes_name_flags(GuestRange *, int);
void sub_001083B0(void); void objects_glue_scale_record_tick(void); int objects_writes_scale_record_tick(GuestRange *, int);
void sub_0009F6C0(void); void objects_glue_state_shown(void);
void sub_0009F790(void); void objects_glue_weapon_activating_message(void); int objects_writes_decline(GuestRange *, int);
void sub_00059140(void); void objects_glue_player_borrow(void);
void sub_000591F0(void); void objects_glue_level_film_begin(void);
void sub_00059260(void); void objects_glue_level_film_end(void);
void sub_0006B870(void); void objects_glue_nearness_thing_set_state(void);
void sub_00058630(void); void objects_glue_clip_movement_put_away(void);
void sub_0006B280(void); void objects_glue_switched_object_set(void);
void sub_0006AF20(void); void objects_glue_places_message(void);
void sub_000685A0(void); void objects_glue_near_paths_update(void);
void sub_000884D0(void); void objects_glue_turn_taking_step(void);
void sub_000115F0(void); void objects_glue_owner_animator_tick(void); int objects_writes_owner_animator_tick(GuestRange *, int);
void sub_00019410(void); void objects_glue_carried_model_step(void); int objects_writes_carried_model_step(GuestRange *, int);
void sub_0004B5B0(void); void objects_glue_effect_model_step(void); int objects_writes_effect_model_step(GuestRange *, int);
void sub_00108EA0(void); void objects_glue_register_child_object(void); int objects_writes_register_child_object(GuestRange *, int);
void sub_0001AA10(void); void objects_glue_clip_sequence_start_step(void);
void sub_0001AB70(void); void objects_glue_clip_sequence_start(void);
void sub_0001A880(void); void objects_glue_clip_sequence_message(void);
void sub_00018AC0(void); void objects_glue_sequence_host_hear(void);
void sub_00018A40(void); void objects_glue_character_play_sequence(void);
void sub_00035610(void); void objects_glue_turning_motion_finish(void);
void sub_00013FC0(void); void objects_glue_wheel_contact(void);
void sub_00017F80(void); void objects_glue_near_player_step(void);
void sub_000180A0(void); void objects_glue_aim_head(void);
void sub_000183E0(void); void objects_glue_aim_body(void);
void sub_00018A90(void); void objects_glue_character_sequence_answer(void);
void sub_0001A270(void); void objects_glue_character_parts_remake(void);
void sub_0001A6B0(void); void objects_glue_character_parts_step(void);
void sub_0001AD50(void); void objects_glue_clip_sequence_hear(void);
void sub_0001B1C0(void); void objects_glue_placed_state_enter(void);
void sub_0001B260(void); void objects_glue_placed_state_leave(void);
void sub_000215A0(void); void objects_glue_turn_state_step(void);
void sub_00033D20(void); void objects_glue_vehicle_motion_step(void);
void sub_0003B7D0(void); void objects_glue_vehicle_smoke_step(void);
void sub_0003B9A0(void); void objects_glue_vehicle_dust_step(void);
void sub_000417D0(void); void objects_glue_given_place(void); int objects_writes_given_place(GuestRange *, int);
void sub_00026710(void); void objects_glue_sequence_answer_zero(void);
void sub_00028290(void); void objects_glue_three_clip_state_enter(void);
void sub_00028AB0(void); void objects_glue_three_clip_state_step(void);
void sub_0002FB40(void); void objects_glue_crowd_places_clear(void);
void sub_0002FD50(void); void objects_glue_crowd_add(void);
void sub_0002F950(void); void objects_glue_crowd_hear(void);
void sub_0002FBC0(void); void objects_glue_crowd_switch(void);
void sub_0001B500(void); void objects_glue_ability_say(void);
void sub_0001B670(void); void objects_glue_ability_step(void);
void sub_000178E0(void); void objects_glue_character_show_hurt(void);
void sub_00012D40(void); void objects_glue_character_body_make(void);
void sub_00017B60(void); void objects_glue_character_take_other_body(void);
void sub_00014370(void); void objects_glue_character_box_make(void);
void sub_0002FE20(void); void objects_glue_crowd_destroy(void);
void sub_0002F350(void); void objects_glue_crowd_labels_draw(void);
void sub_00036FA0(void); void objects_glue_journey_answer_first(void);
void sub_00037210(void); void objects_glue_journey_keeper_delete(void);
void sub_0004A4C0(void); void objects_glue_damage_effect_delete(void);
void sub_000415A0(void); void objects_glue_object_delete(void);
void sub_0004A2B0(void); void objects_glue_object_work_part_set(void);
void sub_0004F4A0(void); void objects_glue_character_play_clip(void);

static const ReadableRoutine k_routines[] = {
    /* easy batch (issue: easy 13) */
    { 0x000C7330u, "addr_270cd4", sub_000C7330, small_glue_addr_270cd4, RET_INT, small_writes_none },
    { 0x000C6EA0u, "addr_270be4", sub_000C6EA0, small_glue_addr_270be4, RET_INT, small_writes_none },
    { 0x000B8410u, "addr_2709ec", sub_000B8410, small_glue_addr_2709ec, RET_INT, small_writes_none },
    { 0x000C72E0u, "empty_class_construct", sub_000C72E0, small_glue_empty_class_construct, RET_INT, small_writes_none },
    { 0x000C7820u, "const_11", sub_000C7820, small_glue_const_11, RET_INT, small_writes_none },
    { 0x000B85E0u, "addr_270a3c", sub_000B85E0, small_glue_addr_270a3c, RET_INT, small_writes_none },
    { 0x000B8500u, "addr_270a14", sub_000B8500, small_glue_addr_270a14, RET_INT, small_writes_none },
    { 0x000AE9B0u, "ready_scale_reset", sub_000AE9B0, small_glue_ready_scale_reset, RET_VOID, small_writes_ready_scale },
    { 0x000DA390u, "vtable_23399c_set", sub_000DA390, small_glue_vtable_23399c_set, RET_VOID, small_writes_ecx_4 },
    { 0x000DA180u, "vtable_23399c_set_self", sub_000DA180, small_glue_vtable_23399c_set_self, RET_INT, small_writes_ecx_4 },
    { 0x000D83C0u, "copy_forward", sub_000D83C0, memstr_glue_copy_forward, RET_INT, memstr_writes_copy_forward },
    { 0x000AAD90u, "variant_pick_field", sub_000AAD90, objects_glue_variant_pick_field, RET_INT, objects_writes_variant_pick_field },
    { 0x000D39A0u, "init_233594", sub_000D39A0, objects_glue_init_233594, RET_INT, objects_writes_init_233594 },
    { 0x000D0160u, "init_d0160", sub_000D0160, objects_glue_init_d0160, RET_INT, objects_writes_init_d0160 },
    { 0x0008C0D0u, "buffer_grow", sub_0008C0D0, objects_glue_buffer_grow, RET_INT, objects_writes_buffer_grow },
    { 0x0008C110u, "buffer_empty", sub_0008C110, objects_glue_buffer_empty, RET_VOID, objects_writes_buffer_empty },
    { 0x000660E0u, "bucket_find", sub_000660E0, containers_glue_bucket_find, RET_VOID, containers_writes_bucket_find },
    { 0x0002EAA0u, "bucket_find24", sub_0002EAA0, containers_glue_bucket_find24, RET_VOID, containers_writes_bucket_find },
    { 0x00069170u, "name_flags_apply", sub_00069170, containers_glue_name_flags_apply, RET_VOID, containers_writes_name_flags },
    { 0x000D5270u, "str_compare_no_case", sub_000D5270, memstr_glue_str_compare_no_case, RET_INT, small_writes_none },
    { 0x000DF0B0u, "named_pool_add", sub_000DF0B0, lists_glue_named_pool_add, RET_INT, lists_writes_named_pool_add },
    { 0x000DEDF0u, "reader_report", sub_000DEDF0, lists_glue_reader_report, RET_VOID, lists_writes_decline },
    { 0x000DD500u, "reader_drop_file", sub_000DD500, lists_glue_reader_drop_file, RET_AL, lists_writes_decline },
    { 0x000DD540u, "reader_read", sub_000DD540, lists_glue_reader_read, RET_AL, lists_writes_decline },
    { 0x000DD4A0u, "reader_open_file", sub_000DD4A0, lists_glue_reader_open_file, RET_AL, lists_writes_decline },
    { 0x000DEDA0u, "named_pool_index_of", sub_000DEDA0, lists_glue_named_pool_index_of, RET_INT, small_writes_none },
    { 0x00035010u, "angle_owner_set_wrapped", sub_00035010, geometry_glue_angle_owner_set_wrapped, RET_INT, geometry_writes_angle_owner_set_wrapped },
    { 0x00135A10u, "has_tracker_position", sub_00135A10, objects_glue_has_tracker_position, RET_INT, objects_writes_arg0_vec3_position },
    { 0x0012D050u, "tracker_vector_40", sub_0012D050, objects_glue_tracker_vector_40, RET_INT, objects_writes_arg0_vec3_position },
    { 0x0012D1B0u, "tracker_vector_50", sub_0012D1B0, objects_glue_tracker_vector_50, RET_INT, objects_writes_arg0_vec3_position },
    { 0x000C0820u, "init_with_two_zero_rows", sub_000C0820, classes_glue_init_with_two_zero_rows, RET_INT, classes_writes_init_with_two_zero_rows },
    { 0x00184260u, "init_with_identity_rows", sub_00184260, classes_glue_init_with_identity_rows, RET_INT, classes_writes_init_with_identity_rows },
    { 0x0004C280u, "angle_minus_base", sub_0004C280, geometry_glue_angle_minus_base, RET_ST0, small_writes_none },
    { 0x00020950u, "construct_2275fc", sub_00020950, classes_glue_construct_2275fc, RET_INT, classes_writes_construct_226e60 },
    { 0x00029990u, "construct_22803c", sub_00029990, classes_glue_construct_22803c, RET_INT, classes_writes_construct_226e60 },
    { 0x000206E0u, "construct_2274b4", sub_000206E0, classes_glue_construct_2274b4, RET_INT, classes_writes_construct_226e60 },
    { 0x0001CA70u, "construct_227044", sub_0001CA70, classes_glue_construct_227044, RET_INT, classes_writes_construct_226e60 },
    { 0x0001D180u, "construct_2271c0", sub_0001D180, classes_glue_construct_2271c0, RET_INT, classes_writes_construct_226e60 },
    { 0x0001D740u, "construct_227268", sub_0001D740, classes_glue_construct_227268, RET_INT, classes_writes_construct_226e60 },
    { 0x000213D0u, "construct_2276ec", sub_000213D0, classes_glue_construct_2276ec, RET_INT, classes_writes_construct_226e60 },
    { 0x00021B10u, "construct_227788", sub_00021B10, classes_glue_construct_227788, RET_INT, classes_writes_construct_226e60 },
    { 0x00021BB0u, "construct_2277d4", sub_00021BB0, classes_glue_construct_2277d4, RET_INT, classes_writes_construct_226e60 },
    { 0x00021EE0u, "construct_22786c", sub_00021EE0, classes_glue_construct_22786c, RET_INT, classes_writes_construct_226e60 },
    { 0x000260E0u, "construct_227af8", sub_000260E0, classes_glue_construct_227af8, RET_INT, classes_writes_construct_226e60 },
    { 0x00026920u, "construct_227be8", sub_00026920, classes_glue_construct_227be8, RET_INT, classes_writes_construct_226e60 },
    { 0x00026F50u, "construct_227ce8", sub_00026F50, classes_glue_construct_227ce8, RET_INT, classes_writes_construct_226e60 },
    { 0x00027A40u, "construct_227d38", sub_00027A40, classes_glue_construct_227d38, RET_INT, classes_writes_construct_226e60 },
    { 0x00028B80u, "construct_227e98", sub_00028B80, classes_glue_construct_227e98, RET_INT, classes_writes_construct_226e60 },
    { 0x00028BF0u, "construct_227ee8", sub_00028BF0, classes_glue_construct_227ee8, RET_INT, classes_writes_construct_226e60 },
    { 0x00028D30u, "construct_227f38", sub_00028D30, classes_glue_construct_227f38, RET_INT, classes_writes_construct_226e60 },
    { 0x00020970u, "construct_227648", sub_00020970, classes_glue_construct_227648, RET_INT, classes_writes_construct_227648 },
    { 0x0001D8F0u, "construct_227308", sub_0001D8F0, classes_glue_construct_227308, RET_INT, classes_writes_construct_227308 },
    { 0x0001CB30u, "construct_2270b8", sub_0001CB30, classes_glue_construct_2270b8, RET_INT, classes_writes_construct_2270b8 },
    { 0x0001CD70u, "construct_227118", sub_0001CD70, classes_glue_construct_227118, RET_INT, classes_writes_construct_227118 },
    { 0x0001B6F0u, "construct_226eac", sub_0001B6F0, classes_glue_construct_226eac, RET_INT, classes_writes_construct_226eac },
    { 0x0001C2E0u, "construct_226fac", sub_0001C2E0, classes_glue_construct_226fac, RET_INT, classes_writes_construct_226fac },
    { 0x00021C50u, "construct_227820", sub_00021C50, classes_glue_construct_227820, RET_INT, classes_writes_state_with_scale },
    { 0x00026BF0u, "construct_227c34", sub_00026BF0, classes_glue_construct_227c34, RET_INT, classes_writes_state_with_scale },
    { 0x00029160u, "construct_227fe8", sub_00029160, classes_glue_construct_227fe8, RET_INT, classes_writes_construct_227fe8 },
    { 0x0001C5E0u, "construct_226ff8", sub_0001C5E0, classes_glue_construct_226ff8, RET_INT, classes_writes_state_with_vector },
    { 0x0002DD90u, "construct_228314", sub_0002DD90, classes_glue_construct_228314, RET_INT, classes_writes_state_with_vector },
    { 0x00028260u, "construct_227e38", sub_00028260, classes_glue_construct_227e38, RET_INT, classes_writes_construct_227e38 },
    { 0x00026900u, "construct_227b98", sub_00026900, classes_glue_construct_227b98, RET_INT, classes_writes_construct_227b98 },
    { 0x00026D70u, "construct_227c90", sub_00026D70, classes_glue_construct_227c90, RET_INT, classes_writes_construct_227c90 },
    { 0x00027ED0u, "construct_227d90", sub_00027ED0, classes_glue_construct_227d90, RET_INT, classes_writes_construct_227d90 },
    { 0x000D54A0u, "string_crc",         sub_000D54A0, strcrc_glue,             RET_INT,  strcrc_writes },
    { 0x00136220u, "string_class_mask", sub_00136220, containers_glue_string_class_mask, RET_INT, small_writes_none },
    { 0x00132060u, "holder_string_class_mask", sub_00132060, containers_glue_holder_string_class_mask, RET_INT, small_writes_none },
    { 0x00133E80u, "wrapped_node_attribute_4", sub_00133E80, containers_glue_wrapped_node_attribute_4, RET_INT, small_writes_none },
    { 0x00181040u, "set_vtable_230c9c", sub_00181040, small_glue_set_vtable_230c9c, RET_VOID, small_writes_set_vtable_230c9c },
    { 0x000809D0u, "record_table_value", sub_000809D0, containers_glue_record_table_value, RET_INT, small_writes_none },
    { 0x00080E10u, "held_record_byte_0x10", sub_00080E10, containers_glue_held_record_byte_0x10, RET_AL, small_writes_none },
    { 0x00080D90u, "part_values_of_thing", sub_00080D90, containers_glue_part_values_of_thing, RET_AL, containers_writes_part_values },
    { 0x00080C90u, "part_values_80c90", sub_00080C90, containers_glue_part_values_80c90, RET_INT, containers_writes_part_values },
    { 0x00080AE0u, "part_values_80ae0", sub_00080AE0, containers_glue_part_values_80ae0, RET_INT, objects_writes_decline },
    { 0x00080BF0u, "part_values_80bf0", sub_00080BF0, containers_glue_part_values_80bf0, RET_INT, containers_writes_part_values },
    { 0x00080A40u, "part_values_80a40", sub_00080A40, containers_glue_part_values_80a40, RET_INT, containers_writes_part_values },
    { 0x0001E3A0u, "dword_pair_set", sub_0001E3A0, small_glue_dword_pair_set, RET_INT, small_writes_dword_pair },
    { 0x00106270u, "instance_mark_dirty_10", sub_00106270, small_glue_instance_mark_dirty_10, RET_INT, small_writes_instance_mark_dirty_10 },
    { 0x001046E0u, "handle_top_flag_set", sub_001046E0, small_glue_handle_top_flag_set, RET_INT, small_writes_handle_ac_4 },
    { 0x000E2800u, "owner_release_links", sub_000E2800, lists_glue_owner_release_links, RET_INT, lists_writes_owner_release_links },
    { 0x000E5220u, "set_release_links_of_kind", sub_000E5220, lists_glue_set_release_links_of_kind, RET_INT, lists_writes_set_release_links_of_kind },
    { 0x000E5270u, "set_place_kind", sub_000E5270, lists_glue_set_place_kind, RET_VOID, lod_writes_decline },
    { 0x000FD630u, "list_44_find_2c_alias", sub_000FD630, lists_glue_list_44_find_2c_alias, RET_INT, leaves_writes_none },
    { 0x00089A10u, "global_265a48", sub_00089A10, small_glue_global_265a48, RET_INT, small_writes_none },
    { 0x000B7950u, "bounds_object_init", sub_000B7950, geometry_glue_bounds_object_init, RET_INT, geometry_writes_bounds_object_init },
    { 0x000C3430u, "pair_holder_take", sub_000C3430, containers_glue_pair_holder_take, RET_INT, containers_writes_pair_holder_take },
    { 0x00136330u, "packed_code", sub_00136330, containers_glue_packed_code, RET_INT, small_writes_none },
    { 0x001362D0u, "collision_filter_code", sub_001362D0, containers_glue_collision_filter_code, RET_INT, containers_writes_arg0_slot },
    { 0x0008AD60u, "keyed_entry12_lookup", sub_0008AD60, arrays_glue_keyed_entry12_lookup, RET_INT, arrays_writes_keyed_entry12_lookup },
    { 0x00132350u, "construct_237b20", sub_00132350, classes_glue_construct_237b20, RET_INT, classes_writes_construct_237b20 },
    { 0x00136C40u, "construct_238180", sub_00136C40, classes_glue_construct_238180, RET_INT, classes_writes_construct_238180 },
    { 0x000B0DC0u, "global_27090c_clear", sub_000B0DC0, small_glue_global_27090c_clear, RET_VOID, small_writes_global_27090c },
    { 0x000D81D0u, "context_release", sub_000D81D0, globals_glue_context_release, RET_INT, globals_writes_context_range },
    { 0x000D9870u, "held_block_release", sub_000D9870, globals_glue_held_block_release, RET_INT, globals_writes_held_block_release },
    { 0x000DBAF0u, "request_buffer_release", sub_000DBAF0, globals_glue_request_buffer_release, RET_INT, globals_writes_context_range },
    { 0x000D9950u, "stretch_owner_destruct", sub_000D9950, globals_glue_stretch_owner_destruct, RET_INT, globals_writes_stretch_owner_destruct },
    { 0x001248F0u, "counted_total", sub_001248F0, small_glue_counted_total, RET_INT, small_writes_none },
    { 0x000CFE50u, "mode_object_set", sub_000CFE50, small_glue_mode_object_set, RET_INT, small_writes_mode_object },
    { 0x00064DF0u, "list_erase_by_key", sub_00064DF0, containers_glue_list_erase_by_key, RET_INT, containers_writes_list_erase_by_key },
    { 0x00065040u, "things_give_flags", sub_00065040, memory_glue_things_give_flags, RET_VOID, objects_writes_decline },
    { 0x00064E50u, "touched_things_sweep_out", sub_00064E50, memory_glue_touched_things_sweep_out, RET_VOID, objects_writes_decline },
    { 0x000650B0u, "thing_sweep_destroy", sub_000650B0, memory_glue_thing_sweep_destroy, RET_VOID, objects_writes_decline },
    { 0x00066930u, "drawable_copy_init", sub_00066930, memory_glue_drawable_copy_init, RET_INT, objects_writes_decline },
    { 0x000669A0u, "drawable_copy_init_b", sub_000669A0, memory_glue_drawable_copy_init_b, RET_INT, objects_writes_decline },
    { 0x00066C90u, "drawn_lists_destroy", sub_00066C90, memory_glue_drawn_lists_destroy, RET_VOID, objects_writes_decline },
    { 0x00066EB0u, "drawn_lists_empty", sub_00066EB0, memory_glue_drawn_lists_empty, RET_VOID, objects_writes_decline },
    { 0x0011A390u, "chain_release_all", sub_0011A390, lists_glue_chain_release_all, RET_INT, lists_writes_chain_release_all },
    { 0x0011A540u, "emitter_places_take", sub_0011A540, lists_glue_emitter_places_take, RET_AL, objects_writes_decline },
    { 0x00110960u, "listed_animation_start_at_mark", sub_00110960, lists_glue_listed_animation_start_at_mark, RET_VOID, objects_writes_decline },
    { 0x000D4260u, "rng_set_seed",       sub_000D4260, rng_glue_set_seed,       RET_VOID, rng_writes },
    { 0x000D4290u, "rng_below",          sub_000D4290, rng_glue_below,          RET_INT,  rng_writes },
    { 0x000D42C0u, "rng_unit",           sub_000D42C0, rng_glue_unit,           RET_ST0,  rng_writes },
    { 0x000AB800u, "cloud_piece_start", sub_000AB800, rng_glue_cloud_piece_start, RET_VOID, rng_writes_cloud_piece_start },
    { 0x000F29B0u, "link_pool_release_chain", sub_000F29B0, lists_glue_link_pool_release_chain, RET_INT, lists_writes_link_pool_release_chain },
    { 0x000F2CE0u, "cell_map_place", sub_000F2CE0, lists_glue_cell_map_place, RET_VOID, lists_writes_cell_map_place },
    { 0x000F2B20u, "cell_map_construct", sub_000F2B20, lists_glue_cell_map_construct, RET_INT, lists_writes_cell_map_construct },
    { 0x000E53A0u, "scene_cells_prepare", sub_000E53A0, lists_glue_scene_cells_prepare, RET_VOID, lod_writes_decline },
    { 0x000E2AB0u, "node_cells_place", sub_000E2AB0, lists_glue_node_cells_place, RET_VOID, lists_writes_node_cells_place },
    { 0x0017F670u, "fft_split_pass", sub_0017F670, fft_glue_split_pass, RET_VOID, fft_writes_split_pass },
    { 0x000AB910u, "random_offset_point", sub_000AB910, rng_glue_random_offset_point, RET_INT, rng_writes_offset_point },
    { 0x000D4300u, "rng_in_range_float", sub_000D4300, rng_glue_in_range_float, RET_ST0,  rng_writes },
    { 0x000D4350u, "rng_in_range_int",   sub_000D4350, rng_glue_in_range_int,   RET_INT,  rng_writes },
    { 0x0010E290u, "hash_find",          sub_0010E290, hash_find_glue,          RET_INT,  hash_find_writes },
    { 0x00095640u, "hash_find_address", sub_00095640, hash_glue_find_address, RET_INT, hash_find_writes },
    { 0x000E3430u, "resource_object_share", sub_000E3430, resources_glue_object_share, RET_INT, resources_writes_object_share },
    { 0x000E3500u, "resource_object_get", sub_000E3500, resources_glue_object_get, RET_INT, resources_writes_decline },
    { 0x000E3330u, "made_table_clear", sub_000E3330, resources_glue_made_table_clear, RET_VOID, resources_writes_decline },
    { 0x000E24F0u, "scene_node_load", sub_000E24F0, resources_glue_scene_node_load, RET_VOID, resources_writes_decline },
    { 0x000E7860u, "placed_list_load", sub_000E7860, resources_glue_placed_list_load, RET_VOID, resources_writes_decline },
    { 0x000F59E0u, "model_in_node_load", sub_000F59E0, resources_glue_model_in_node_load, RET_VOID, resources_writes_decline },
    { 0x000F3A20u, "material_model_load", sub_000F3A20, resources_glue_material_model_load, RET_VOID, resources_writes_decline },
    { 0x000F39B0u, "material_model_destroy", sub_000F39B0, resources_glue_material_model_destroy, RET_VOID, resources_writes_decline },
    { 0x000F0750u, "ground_load", sub_000F0750, resources_glue_ground_load, RET_VOID, resources_writes_decline },
    { 0x000E8C40u, "plant_patch_load", sub_000E8C40, resources_glue_plant_patch_load, RET_VOID, resources_writes_decline },
    { 0x000F0CE0u, "skin_data_ready", sub_000F0CE0, resources_glue_skin_data_ready, RET_VOID, resources_writes_decline },
    { 0x000F07F0u, "ground_data_ready", sub_000F07F0, resources_glue_ground_data_ready, RET_VOID, resources_writes_decline },
    { 0x000E6DF0u, "mesh_data_ready", sub_000E6DF0, resources_glue_mesh_data_ready, RET_VOID, resources_writes_decline },
    { 0x000F38C0u, "pair_user_load", sub_000F38C0, resources_glue_pair_user_load, RET_VOID, resources_writes_decline },
    { 0x000E3390u, "object_maker_empty", sub_000E3390, resources_glue_object_maker_empty, RET_VOID, resources_writes_decline },
    { 0x000E3080u, "object_sets_keep", sub_000E3080, resources_glue_object_sets_keep, RET_VOID, resources_writes_object_sets_keep },
    { 0x000E3200u, "object_sets_forget", sub_000E3200, resources_glue_object_sets_forget, RET_VOID, resources_writes_decline },
    { 0x000E3540u, "resource_object_make", sub_000E3540, resources_glue_object_make, RET_INT, resources_writes_decline },
    { 0x000E3650u, "shared_object_copy", sub_000E3650, resources_glue_shared_object_copy, RET_INT, resources_writes_shared_object_copy },
    { 0x000E8BD0u, "plants_buffers_make", sub_000E8BD0, resources_glue_plants_buffers_make, RET_VOID, resources_writes_plants_buffers_make },
    { 0x000E6AC0u, "mesh_buffers_make", sub_000E6AC0, resources_glue_mesh_buffers_make, RET_VOID, resources_writes_decline },
    { 0x000E3320u, "object_state_copy", sub_000E3320, resources_glue_object_state_copy, RET_INT, resources_writes_decline },
    { 0x000F0900u, "boned_model_make_state", sub_000F0900, resources_glue_boned_model_make_state, RET_INT, resources_writes_decline },
    { 0x000F3990u, "simple_model_make_state", sub_000F3990, resources_glue_simple_model_make_state, RET_INT, resources_writes_decline },
    { 0x000F81E0u, "kept_resource_find", sub_000F81E0, resources_glue_kept_resource_find, RET_AL, resources_writes_kept_resource_find },
    { 0x001000C0u, "material_set_by_name", sub_001000C0, resources_glue_material_set_by_name, RET_VOID, resources_writes_decline },
    { 0x0010F040u, "track_set_curves", sub_0010F040, resources_glue_track_set_curves, RET_AL, resources_writes_track_set_curves },
    { 0x00063E30u, "placement_record_of", sub_00063E30, hash_glue_placement_record_of, RET_INT, hash_writes_placement_record_of },
    { 0x000D4160u, "scalar_sqrt", sub_000D4160, vecmath_glue_sqrt, RET_ST0, vecmath_writes_none },
    { 0x000D4170u, "scalar_div_sqrt", sub_000D4170, vecmath_glue_div_sqrt, RET_ST0, vecmath_writes_none },
    { 0x000D41A0u, "scalar_abs", sub_000D41A0, vecmath_glue_abs, RET_ST0, vecmath_writes_none },
    { 0x000D4420u, "fast_cos", sub_000D4420, vecmath_glue_cos, RET_ST0, vecmath_writes_none },
    { 0x000D44D0u, "fast_sin", sub_000D44D0, vecmath_glue_sin, RET_ST0, vecmath_writes_none },
    { 0x0017BAA0u, "fast_atan2", sub_0017BAA0, vecmath_glue_fast_atan2, RET_ST0, vecmath_writes_none },
    { 0x000D7330u, "sphere_grow", sub_000D7330, vecmath_glue_sphere_grow, RET_INT, vecmath_writes_sphere_grow },
    { 0x0007B880u, "follow_step", sub_0007B880, vecmath_glue_follow_step, RET_INT, vecmath_writes_follow_step },
    { 0x00053FF0u, "ease_toward", sub_00053FF0, vecmath_glue_ease_toward, RET_ST0, vecmath_writes_none },
    { 0x0018CFB0u, "quat_cross_dot", sub_0018CFB0, vecmath_glue_quat_cross_dot, RET_INT, vecmath_writes_quat_cross_dot },
    { 0x000D4770u, "vec3_add", sub_000D4770, vecmath_glue_add, RET_INT, vecmath_writes_ecx_vec },
    { 0x000D4820u, "vec3_sub", sub_000D4820, vecmath_glue_sub, RET_INT, vecmath_writes_ecx_vec },
    { 0x000D4A10u, "vec3_scale", sub_000D4A10, vecmath_glue_scale, RET_VOID, vecmath_writes_ecx_vec },
    { 0x000D4B10u, "vec3_add_scaled", sub_000D4B10, vecmath_glue_add_scaled, RET_VOID, vecmath_writes_ecx_vec },
    { 0x000D4DD0u, "vec3_dot", sub_000D4DD0, vecmath_glue_dot, RET_ST0, vecmath_writes_none },
    { 0x000D4E40u, "vec3_length", sub_000D4E40, vecmath_glue_length, RET_ST0, vecmath_writes_none },
    { 0x000D4EA0u, "vec3_length_sq", sub_000D4EA0, vecmath_glue_length_sq, RET_ST0, vecmath_writes_none },
    { 0x000D4F40u, "vec3_distance_sq", sub_000D4F40, vecmath_glue_distance_sq, RET_ST0, vecmath_writes_none },
    { 0x000D5010u, "vec3_normalize", sub_000D5010, vecmath_glue_normalize, RET_VOID, vecmath_writes_ecx_vec },
    { 0x0010E810u, "three_pools_construct", sub_0010E810, hash_glue_three_pools_construct, RET_INT, hash_writes_three_pools_construct },
    { 0x0010E3F0u, "hash_get_value", sub_0010E3F0, hash_get_value_glue, RET_INT, hash_writes_none },
    { 0x00109F70u, "global_table_get_value", sub_00109F70, global_table_get_value_glue, RET_INT, hash_writes_none },
    { 0x00110230u, "table_owner_get_value", sub_00110230, table_owner_glue_get_value, RET_INT, table_owner_writes_get_value },
    { 0x000DC6B0u, "resource_find", sub_000DC6B0, resources_glue_find, RET_INT, resources_writes_arg_slots },
    { 0x000DB500u, "resource_manager_find", sub_000DB500, resources_glue_manager_find, RET_INT, resources_writes_arg_slots },
    { 0x000DB1E0u, "resource_manager_find_first", sub_000DB1E0, resources_glue_manager_find_first, RET_INT, resources_writes_arg_slots },
    { 0x0010F010u, "damage_multiplier", sub_0010F010, resources_glue_damage_multiplier, RET_ST0, small_writes_none },
    { 0x000D81B0u, "context_take", sub_000D81B0, globals_glue_context_take, RET_INT, globals_writes_context_range },
    { 0x000DBA60u, "context_take_pages", sub_000DBA60, globals_glue_context_take_pages, RET_INT, globals_writes_context_take_pages },
    { 0x000DBAD0u, "source_take_pages", sub_000DBAD0, globals_glue_source_take_pages, RET_INT, globals_writes_context_take_pages },
    { 0x000DBB80u, "block_move_to_other_end", sub_000DBB80, globals_glue_block_move_to_other_end, RET_VOID, small_writes_decline },
    { 0x000DBC20u, "loaded_block_place", sub_000DBC20, globals_glue_loaded_block_place, RET_VOID, small_writes_decline },
    { 0x000DC830u, "source_block_read", sub_000DC830, globals_glue_source_block_read, RET_AL, small_writes_decline },
    { 0x000DC780u, "source_block_open", sub_000DC780, globals_glue_source_block_open, RET_AL, small_writes_decline },
    { 0x000DC160u, "source_set_up", sub_000DC160, globals_glue_source_set_up, RET_VOID, small_writes_decline },
    { 0x000DA2E0u, "heap_init", sub_000DA2E0, memory_glue_heap_init, RET_INT, memory_writes_heap_init },
    { 0x000DA220u, "heap_merge", sub_000DA220, memory_glue_heap_merge, RET_INT, memory_writes_heap_merge },
    { 0x000DA3A0u, "heap_grow", sub_000DA3A0, memory_glue_heap_grow, RET_INT, memory_writes_heap_grow },
    { 0x00106A00u, "character_change_health", sub_00106A00, health_glue_character_change, RET_VOID, health_writes_character_change },
    { 0x00106A80u, "character_set_health_fraction", sub_00106A80, health_glue_character_set_fraction, RET_VOID, health_writes_character_set_fraction },
    { 0x000D49A0u, "vec4_mul_in_place", sub_000D49A0, vecmath_glue_vec4_mul_in_place, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x000D4DF0u, "vec4_dot_wzyx", sub_000D4DF0, vecmath_glue_vec4_dot_wzyx, RET_ST0, vecmath_writes_none },
    { 0x000E5B00u, "mat_map_point2", sub_000E5B00, vecmath_glue_mat_map_point2, RET_INT, vecmath_writes_arg0_vec2 },
    { 0x00093290u, "mat_map_point2_in_place", sub_00093290, vecmath_glue_mat_map_point2_in_place, RET_INT, vecmath_writes_edx_vec2 },
    { 0x00092C90u, "spin_angles_advance", sub_00092C90, weapons_glue_spin_angles_advance, RET_INT, weapons_writes_spin_angles },
    { 0x00093260u, "anim_cursors_reset", sub_00093260, weapons_glue_anim_cursors_reset, RET_INT, weapons_writes_anim_cursors },
    { 0x000932C0u, "record37_copy", sub_000932C0, weapons_glue_record37_copy, RET_INT, weapons_writes_record37 },
    { 0x000A8260u, "weapon_message", sub_000A8260, weapons_glue_weapon_message, RET_VOID, weapons_writes_weapon_message },
    { 0x000472E0u, "damage_record_copy", sub_000472E0, damage_glue_record_copy, RET_INT, damage_writes_record },
    { 0x00018FF0u, "damage_record_source_word", sub_00018FF0, damage_glue_record_source_word, RET_INT, damage_writes_none },
    { 0x000508D0u, "linked_flag_bit1", sub_000508D0, damage_glue_linked_flag_bit1, RET_INT, damage_writes_none },
    { 0x0004F7A0u, "set_0xe8_unless_state", sub_0004F7A0, damage_glue_set_0xe8_unless_state, RET_INT, damage_writes_0xe8 },
    { 0x00050E70u, "remember_hit_vector", sub_00050E70, damage_glue_remember_hit_vector, RET_INT, damage_writes_hit_vector },
    { 0x00059560u, "gauge_set", sub_00059560, damage_glue_gauge_set, RET_INT, damage_writes_gauge },
    { 0x0007E880u, "gauge_drain", sub_0007E880, damage_glue_gauge_drain, RET_INT, damage_writes_gauge },
    { 0x000D8E80u, "spline_eval", sub_000D8E80, vecmath_glue_spline_eval, RET_VOID, vecmath_writes_spline_eval },
    { 0x000D8FF0u, "spline_eval_at", sub_000D8FF0, vecmath_glue_spline_eval_at, RET_VOID, vecmath_writes_spline_eval_at },
    { 0x00092330u, "spline_path_point", sub_00092330, vecmath_glue_spline_path_point, RET_INT, vecmath_writes_spline_path_point },
    { 0x00092EF0u, "spline_path_describe", sub_00092EF0, vecmath_glue_spline_path_describe, RET_VOID, objects_writes_decline },
    { 0x001A7480u, "draw_list_append_11801", sub_001A7480, view_glue_draw_list_append_11801, RET_INT, view_writes_draw_list_append_11801 },
    { 0x001342B0u, "inline_dword_array_make_room", sub_001342B0, containers_glue_inline_make_room, RET_INT, containers_writes_inline_make_room },
    { 0x0001E770u, "sized_qword_array_erase", sub_0001E770, containers_glue_sized_qword_array_erase, RET_INT, containers_writes_sized_qword_array_erase },
    { 0x001317E0u, "pivot_set_angle", sub_001317E0, geometry_glue_pivot_set_angle, RET_INT, geometry_writes_pivot_set_angle },
    { 0x0012B280u, "pivot_controller_set", sub_0012B280, geometry_glue_pivot_controller_set, RET_INT, geometry_writes_pivot_controller_set },
    { 0x00134340u, "inline_dword_array_append_from", sub_00134340, containers_glue_inline_dword_array_append_from, RET_INT, containers_writes_inline_dword_array_append },
    { 0x00134450u, "inline_ids_find_or_append", sub_00134450, containers_glue_inline_ids_find_or_append, RET_INT, containers_writes_inline_ids_find_or_append },
    { 0x001344C0u, "inline_ids_erase_value", sub_001344C0, containers_glue_inline_ids_erase_value, RET_INT, containers_writes_inline_ids_erase_value },
    { 0x00180A30u, "class_merge", sub_00180A30, containers_glue_class_merge, RET_INT, containers_writes_class_merge },
    { 0x00180AF0u, "class_resolve_all", sub_00180AF0, containers_glue_class_resolve_all, RET_INT, containers_writes_class_resolve_all },
    { 0x000DFED0u, "frustum_sphere_test", sub_000DFED0, view_glue_frustum_sphere_test, RET_AL, view_writes_frustum_sphere_test },
    { 0x000DF0E0u, "frustum_box_test", sub_000DF0E0, view_glue_frustum_box_test, RET_AL, view_writes_frustum_box_test },
    { 0x000E5970u, "uv_transform_build", sub_000E5970, vecmath_glue_uv_transform_build, RET_VOID, vecmath_writes_uv_transform },
    { 0x000CE410u, "step_track_sample", sub_000CE410, anim_glue_step_track_sample, RET_INT, anim_writes_arg1_word },
    { 0x000CED40u, "clip_key_range",   sub_000CED40, animation_glue_clip_key_range, RET_INT, animation_writes_clip_key_range },
    { 0x000CF050u, "block_curve_sample", sub_000CF050, animation_glue_block_curve_sample, RET_VOID, animation_writes_block_curve_sample },
    { 0x000CBAB0u, "sampler_block_rearm", sub_000CBAB0, animation_glue_sampler_block_rearm, RET_VOID, animation_writes_sampler_block_rearm },
    { 0x000D5B00u, "quat_interp", sub_000D5B00, animation_glue_quat_interp, RET_VOID, animation_writes_quat_interp },
    { 0x000CDDA0u, "quat_track_sample", sub_000CDDA0, animation_glue_quat_track_sample, RET_INT, animation_writes_quat_track_sample },
    { 0x000CF390u, "track_entry_sample", sub_000CF390, animation_glue_track_entry, RET_VOID, animation_writes_track_entry },
    { 0x000CB630u, "clip_pose_skin", sub_000CB630, animation_glue_clip_pose_skin, RET_VOID, animation_writes_clip_pose_skin },
    { 0x000CB330u, "clip_sample", sub_000CB330, animation_glue_clip_sample, RET_VOID, animation_writes_clip_sample },
    { 0x000CC970u, "channel_resample", sub_000CC970, animation_glue_channel_resample, RET_VOID, animation_writes_channel_resample },
    { 0x000CCD90u, "animator_tick", sub_000CCD90, animation_glue_animator_tick, RET_INT, animation_writes_animator_tick },
    { 0x000883A0u, "speed_band_select", sub_000883A0, locomotion_glue_speed_band_select, RET_INT, locomotion_writes_speed_band_select },
    { 0x00056DC0u, "locomotion_drive", sub_00056DC0, locomotion_glue_drive, RET_VOID, locomotion_writes_drive },
    { 0x000536B0u, "mover_stand", sub_000536B0, locomotion_glue_mover_stand, RET_VOID, movement_owner_writes_decline },
    { 0x00053540u, "mover_turn_clips", sub_00053540, locomotion_glue_mover_turn_clips, RET_AL, movement_owner_writes_decline },
    { 0x00055D20u, "mover_first_state", sub_00055D20, locomotion_glue_mover_first_state, RET_VOID, movement_owner_writes_decline },
    { 0x00055700u, "mover_ability_once_state", sub_00055700, locomotion_glue_mover_ability_once_state, RET_VOID, movement_owner_writes_decline },
    { 0x000555D0u, "mover_ability_state", sub_000555D0, locomotion_glue_mover_ability_state, RET_VOID, movement_owner_writes_decline },
    { 0x00054C60u, "mover_fall_state", sub_00054C60, locomotion_glue_mover_fall_state, RET_VOID, movement_owner_writes_decline },
    { 0x00054B20u, "mover_air_state", sub_00054B20, locomotion_glue_mover_air_state, RET_VOID, movement_owner_writes_decline },
    { 0x000532F0u, "mover_thing_state", sub_000532F0, locomotion_glue_mover_thing_state, RET_VOID, movement_owner_writes_decline },
    { 0x00053160u, "mover_in_hand_state", sub_00053160, locomotion_glue_mover_in_hand_state, RET_VOID, movement_owner_writes_decline },
    { 0x00052F20u, "mover_once_state", sub_00052F20, locomotion_glue_mover_once_state, RET_VOID, movement_owner_writes_decline },
    { 0x000CC780u, "clip_start", sub_000CC780, animation_glue_clip_start, RET_VOID, animation_writes_clip_start },
    { 0x000FA080u, "clip_keeper_put_away", sub_000FA080, animation_glue_clip_keeper_put_away, RET_VOID, animation_writes_decline },
    { 0x000FA100u, "clip_keeper_take_up", sub_000FA100, animation_glue_clip_keeper_take_up, RET_VOID, animation_writes_decline },
    { 0x000FA2E0u, "clip_event_pass", sub_000FA2E0, animation_glue_clip_event_pass, RET_VOID, animation_writes_decline },
    { 0x00108B90u, "clip_event_do", sub_00108B90, animation_glue_clip_event_do, RET_VOID, animation_writes_decline },
    { 0x00111CE0u, "scripted_scene_step", sub_00111CE0, animation_glue_scripted_scene_step, RET_AL, animation_writes_decline },
    { 0x000CF570u, "track_entry_pose", sub_000CF570, animation_glue_track_entry_pose, RET_VOID, movement_state_writes_decline },
    { 0x000CF670u, "blend_tracks_make", sub_000CF670, animation_glue_blend_tracks_make, RET_VOID, lod_writes_decline },
    { 0x000CB490u, "channel_pose_at", sub_000CB490, animation_glue_channel_pose_at, RET_VOID, movement_state_writes_decline },
    { 0x000CBB30u, "channel_sample", sub_000CBB30, animation_glue_channel_sample, RET_VOID, animation_writes_channel_sample },
    { 0x000CF470u, "track_entry_cursor", sub_000CF470, animation_glue_track_entry_cursor, RET_VOID, animation_writes_track_entry_cursor },
    { 0x000CF080u, "curve_block_sample", sub_000CF080, animation_glue_curve_block_sample, RET_VOID, animation_writes_curve_block_sample },
    { 0x000CDF40u, "curve_track_sample", sub_000CDF40, anim_glue_curve_track_sample, RET_INT, anim_writes_arg1_word },
    { 0x000CD0B0u, "vec3_track_sample", sub_000CD0B0, vecmath_glue_vec3_track_sample, RET_INT, vecmath_writes_arg1_vec3 },
    { 0x000CD850u, "float_vec3_track_sample", sub_000CD850, vecmath_glue_float_vec3_track_sample, RET_INT, vecmath_writes_float_vec3_track_sample },
    { 0x000CCDC0u, "vec3_key_pack", sub_000CCDC0, vecmath_glue_vec3_key_pack, RET_INT, vecmath_writes_vec3_key },
    { 0x000CE9E0u, "texture_anim_eval", sub_000CE9E0, anim_glue_texture_anim_eval, RET_VOID, anim_writes_texture_anim_eval },
    { 0x000933E0u, "texture_anim_player_update", sub_000933E0, anim_glue_texture_anim_player_update, RET_VOID, anim_writes_texture_anim_player_update },
    { 0x000CEB80u, "material_anim_apply", sub_000CEB80, anim_glue_material_anim_apply, RET_VOID, anim_writes_material_anim_apply },
    { 0x0011DAC0u, "material_anim_play", sub_0011DAC0, anim_glue_material_anim_play, RET_AL, anim_writes_material_anim_play },
    { 0x0011DC50u, "material_anim_message", sub_0011DC50, anim_glue_material_anim_message, RET_INT, anim_writes_material_anim_message },
    { 0x000A5600u, "pk_is_kind", sub_000A5600, abilities_glue_pk_is_kind, RET_INT, abilities_writes_none },
    { 0x0008C290u, "as_kind_b1401582", sub_0008C290, abilities_glue_as_kind_b1401582, RET_INT, abilities_writes_none },
    { 0x00051010u, "as_rigid_body", sub_00051010, abilities_glue_as_rigid_body, RET_INT, abilities_writes_none },
    { 0x00061A90u, "as_target_reticle", sub_00061A90, abilities_glue_as_target_reticle, RET_INT, abilities_writes_none },
    { 0x000A56C0u, "pk_mode_allows", sub_000A56C0, abilities_glue_pk_mode_allows, RET_INT, abilities_writes_none },
    { 0x000A56F0u, "pk_mode_count", sub_000A56F0, abilities_glue_pk_mode_count, RET_INT, abilities_writes_none },
    { 0x0003F8D0u, "sign_of", sub_0003F8D0, abilities_glue_sign_of, RET_ST0, abilities_writes_none },
    { 0x000A58A0u, "pk_steer", sub_000A58A0, abilities_glue_pk_steer, RET_VOID, abilities_writes_pk_steer },
    { 0x0006E7D0u, "sorted_ids_lower_bound", sub_0006E7D0, containers_glue_sorted_ids_lower_bound, RET_INT, containers_writes_arg0_word },
    { 0x0006E970u, "sorted_ids_subtract", sub_0006E970, containers_glue_sorted_ids_subtract, RET_VOID, containers_writes_sorted_ids_subtract },
    { 0x00015600u, "as_kind_1975bced", sub_00015600, abilities_glue_as_kind_1975bced, RET_INT, abilities_writes_none },
    { 0x0005C260u, "as_lockable_object", sub_0005C260, abilities_glue_as_lockable_object, RET_INT, abilities_writes_none },
    { 0x00018BD0u, "as_kind_883240fc", sub_00018BD0, abilities_glue_as_kind_883240fc, RET_INT, abilities_writes_none },
    { 0x00018BF0u, "as_kind_00679937", sub_00018BF0, abilities_glue_as_kind_00679937, RET_INT, abilities_writes_none },
    { 0x0004DC90u, "as_kind_71c8df8f", sub_0004DC90, abilities_glue_as_kind_71c8df8f, RET_INT, abilities_writes_none },
    { 0x00019D40u, "character_state_pass_28", sub_00019D40, abilities_glue_character_state_pass_28, RET_INT, abilities_writes_none },
    { 0x00062530u, "as_pk_ability", sub_00062530, abilities_glue_as_pk_ability, RET_INT, abilities_writes_none },
    { 0x00053FB0u, "as_steered_ability", sub_00053FB0, abilities_glue_as_steered_ability, RET_INT, abilities_writes_none },
    { 0x00053FD0u, "as_stick_mover", sub_00053FD0, abilities_glue_as_stick_mover, RET_INT, abilities_writes_none },
    { 0x00015620u, "as_kind_54473a6e", sub_00015620, abilities_glue_as_kind_54473a6e, RET_INT, abilities_writes_none },
    { 0x00081A30u, "is_of_kind_684ceb37", sub_00081A30, abilities_glue_is_of_kind_684ceb37, RET_INT, abilities_writes_none },
    { 0x00081A50u, "is_of_kind_00679937", sub_00081A50, abilities_glue_is_of_kind_00679937, RET_INT, abilities_writes_none },
    { 0x0004A350u, "as_kind_6e347c52", sub_0004A350, abilities_glue_as_kind_6e347c52, RET_INT, abilities_writes_none },
    { 0x000112E0u, "sub_0x110_field_18", sub_000112E0, abilities_glue_sub_0x110_field_18, RET_INT, abilities_writes_none },
    { 0x0001E330u, "best_slot_offer", sub_0001E330, damage_glue_best_slot_offer, RET_INT, damage_writes_best_slot_offer },
    { 0x0001E3C0u, "tagged_reset", sub_0001E3C0, damage_glue_tagged_reset, RET_INT, damage_writes_tagged_reset },
    { 0x0001E4E0u, "ability_use", sub_0001E4E0, damage_glue_ability_use, RET_AL, objects_writes_decline },
    { 0x0001E5D0u, "ability_set_fallback", sub_0001E5D0, damage_glue_ability_set_fallback, RET_AL, objects_writes_decline },
    { 0x0001E630u, "ability_fallback_choose", sub_0001E630, damage_glue_ability_fallback_choose, RET_AL, objects_writes_decline },
    { 0x0001E870u, "ability_change", sub_0001E870, damage_glue_ability_change, RET_VOID, objects_writes_decline },
    { 0x0001E9B0u, "ability_keeper_step", sub_0001E9B0, damage_glue_ability_keeper_step, RET_VOID, objects_writes_decline },
    { 0x000595B0u, "filling_gauge_construct", sub_000595B0, damage_glue_filling_gauge_construct, RET_INT, damage_writes_filling_gauge_construct },
    { 0x00059510u, "filling_gauge_wait", sub_00059510, damage_glue_filling_gauge_wait, RET_VOID, damage_writes_filling_gauge_wait },
    { 0x00015820u, "damage_record_init", sub_00015820, damage_glue_damage_record_init, RET_INT, damage_writes_damage_record_init },
    { 0x00079BF0u, "blast_push", sub_00079BF0, damage_glue_blast_push, RET_VOID, damage_writes_blast },
    { 0x00079B50u, "blast_hurt", sub_00079B50, damage_glue_blast_hurt, RET_VOID, damage_writes_blast },
    { 0x0001E6D0u, "best_slot_forget_offered", sub_0001E6D0, damage_glue_best_slot_forget_offered, RET_VOID, damage_writes_best_slot_forget_offered },
    { 0x001226A0u, "movie_is_playing", sub_001226A0, movie_glue_is_playing, RET_INT, movie_writes_none },
    { 0x00122760u, "movie_draw", sub_00122760, movie_glue_draw, RET_VOID, movie_writes_decline },
    { 0x001129F0u, "lua_cin_is_ready", sub_001129F0, movie_glue_lua_cin_is_ready, RET_INT, movie_writes_decline },
    { 0x00112A60u, "lua_cin_play", sub_00112A60, movie_glue_lua_cin_play, RET_INT, movie_writes_decline },
    { 0x00112B30u, "lua_cin_stop", sub_00112B30, movie_glue_lua_cin_stop, RET_INT, movie_writes_decline },
    { 0x00112C90u, "lua_cin_load", sub_00112C90, movie_glue_lua_cin_load, RET_INT, movie_writes_decline },
    { 0x00112D80u, "cinematic_library_construct", sub_00112D80, movie_glue_cinematic_library_construct, RET_INT, movie_writes_decline },
    { 0x00111B60u, "cinematic_callback_push", sub_00111B60, movie_glue_cinematic_callback_push, RET_INT, movie_writes_decline },
    { 0x00111C40u, "cinematic_models_loaded", sub_00111C40, movie_glue_cinematic_models_loaded, RET_INT, movie_writes_decline },
    { 0x00112890u, "cinematic_destroy", sub_00112890, movie_glue_cinematic_destroy, RET_VOID, movie_writes_decline },
    { 0x00122D70u, "film_step", sub_00122D70, movie_glue_film_step, RET_AL, movie_writes_decline },
    { 0x00122970u, "movie_stop_from_game", sub_00122970, movie_glue_stop_from_game, RET_VOID, movie_writes_decline },
    { 0x00122910u, "lua_movie_is_playing", sub_00122910, movie_glue_lua_is_playing, RET_INT, movie_writes_lua_push },
    { 0x00122780u, "movie_full_screen", sub_00122780, movie_glue_full_screen, RET_AL, movie_writes_decline },
    { 0x00122AB0u, "lua_movie_full_screen", sub_00122AB0, movie_glue_lua_full_screen, RET_INT, movie_writes_decline },
    { 0x00122850u, "movie_stop", sub_00122850, movie_glue_stop, RET_VOID, movie_writes_decline },
    { 0x00122B00u, "lua_movie_stop", sub_00122B00, movie_glue_lua_stop, RET_INT, movie_writes_decline },
    { 0x0005A1E0u, "currency_register", sub_0005A1E0, script_glue_currency_register, RET_VOID, script_writes_decline },
    { 0x0005BC20u, "fear_register", sub_0005BC20, script_glue_fear_register, RET_VOID, script_writes_decline },
    { 0x0006ABA0u, "instance_register", sub_0006ABA0, script_glue_instance_register, RET_VOID, script_writes_decline },
    { 0x0006B640u, "mag_register", sub_0006B640, script_glue_mag_register, RET_VOID, script_writes_decline },
    { 0x0005AC00u, "environment_library_open", sub_0005AC00, script_glue_environment_library_open, RET_VOID, script_writes_decline },
    { 0x0006B0F0u, "landing_library_open", sub_0006B0F0, script_glue_landing_library_open, RET_VOID, script_writes_decline },
    { 0x000F9090u, "gui_part_construct", sub_000F9090, script_glue_gui_part_construct, RET_INT, script_writes_decline },
    { 0x000F8FB0u, "gui_part_call", sub_000F8FB0, script_glue_gui_part_call, RET_VOID, script_writes_decline },
    { 0x000F86A0u, "gui_close", sub_000F86A0, script_glue_gui_close, RET_VOID, script_writes_decline },
    { 0x000F8630u, "gui_open", sub_000F8630, script_glue_gui_open, RET_VOID, script_writes_decline },
    { 0x000D0AB0u, "sound_native", sub_000D0AB0, script_glue_sound_native, RET_INT, script_writes_decline },
    { 0x000E4540u, "graphics_library_open", sub_000E4540, script_glue_graphics_library_open, RET_VOID, script_writes_decline },
    { 0x00059F50u, "currency_native", sub_00059F50, script_glue_currency_native, RET_INT, script_writes_decline },
    { 0x0005A6A0u, "environment_set_param", sub_0005A6A0, script_glue_environment_set_param, RET_INT, script_writes_decline },
    { 0x0005BA00u, "fear_native", sub_0005BA00, script_glue_fear_native, RET_INT, script_writes_decline },
    { 0x00061500u, "radar_add_region", sub_00061500, script_glue_radar_add_region, RET_INT, script_writes_decline },
    { 0x00061620u, "radar_add_tag", sub_00061620, script_glue_radar_add_tag, RET_INT, script_writes_decline },
    { 0x00061720u, "radar_add_group", sub_00061720, script_glue_radar_add_group, RET_INT, script_writes_decline },
    { 0x00061380u, "radar_remove_region", sub_00061380, script_glue_radar_remove_region, RET_INT, script_writes_decline },
    { 0x00061820u, "radar_library_open", sub_00061820, script_glue_radar_library_open, RET_VOID, script_writes_decline },
    { 0x0005E630u, "hud_scripts_end", sub_0005E630, script_glue_hud_scripts_end, RET_VOID, script_writes_decline },
    { 0x0006ABC0u, "landing_set_zone_marker", sub_0006ABC0, script_glue_landing_set_zone_marker, RET_INT, script_writes_decline },
    { 0x0006AC10u, "landing_set_lock", sub_0006AC10, script_glue_landing_set_lock, RET_INT, script_writes_decline },
    { 0x0006B4A0u, "mag_native", sub_0006B4A0, script_glue_mag_native, RET_INT, script_writes_decline },
    { 0x00068FE0u, "entry_take_behavior", sub_00068FE0, script_glue_entry_take_behavior, RET_AL, script_writes_decline },
    { 0x00069060u, "entry_take_count", sub_00069060, script_glue_entry_take_count, RET_AL, script_writes_decline },
    { 0x00069100u, "entry_take_tag", sub_00069100, script_glue_entry_take_tag, RET_AL, script_writes_decline },
    { 0x000692A0u, "entry_take_range", sub_000692A0, script_glue_entry_take_range, RET_AL, script_writes_decline },
    { 0x000693B0u, "entry_take_flags", sub_000693B0, script_glue_entry_take_flags, RET_AL, script_writes_decline },
    { 0x000696C0u, "entry_take_type", sub_000696C0, script_glue_entry_take_type, RET_AL, script_writes_decline },
    { 0x00069B70u, "object_event_tell", sub_00069B70, script_glue_object_event_tell, RET_VOID, script_writes_decline },
    { 0x00069C30u, "object_destroyed_tell", sub_00069C30, script_glue_object_destroyed_tell, RET_VOID, script_writes_decline },
    { 0x0006A130u, "object_listen", sub_0006A130, script_glue_object_listen, RET_VOID, script_writes_decline },
    { 0x0006DC10u, "objective_init", sub_0006DC10, script_glue_objective_init, RET_INT, script_writes_decline },
    { 0x000705E0u, "delay_objective_construct", sub_000705E0, script_glue_delay_objective_construct, RET_INT, script_writes_decline },
    { 0x0006F800u, "region_objective_construct", sub_0006F800, script_glue_region_objective_construct, RET_INT, script_writes_decline },
    { 0x0006F650u, "tag_objective_construct", sub_0006F650, script_glue_tag_objective_construct, RET_INT, script_writes_decline },
    { 0x0006DD60u, "objective_call", sub_0006DD60, script_glue_objective_call, RET_INT, script_writes_decline },
    { 0x0006F2F0u, "objective_set_mode", sub_0006F2F0, script_glue_objective_set_mode, RET_INT, script_writes_decline },
    { 0x00089360u, "powerup_natives", sub_00089360, script_glue_powerup_natives, RET_INT, script_writes_decline },
    { 0x0006F500u, "two_test_objective_set", sub_0006F500, script_glue_two_test_objective_set, RET_INT, script_writes_decline },
    { 0x0006F5E0u, "objective_set_tag", sub_0006F5E0, script_glue_objective_set_tag, RET_INT, script_writes_decline },
    { 0x0006F870u, "region_objective_set", sub_0006F870, script_glue_region_objective_set, RET_INT, script_writes_decline },
    { 0x000DABD0u, "title_told", sub_000DABD0, script_glue_title_told, RET_INT, script_writes_decline },
    { 0x000DDA20u, "driver_native", sub_000DDA20, script_glue_driver_native, RET_INT, script_writes_decline },
    { 0x00069950u, "ranked_records_set", sub_00069950, script_glue_ranked_records_set, RET_VOID, script_writes_decline },
    { 0x0006E3A0u, "objective_22b954_construct", sub_0006E3A0, script_glue_objective_22b954_construct, RET_INT, script_writes_decline },
    { 0x0006F3F0u, "objective_22ba0c_construct", sub_0006F3F0, script_glue_objective_22ba0c_construct, RET_INT, script_writes_decline },
    { 0x0006E0A0u, "objective_step_by_script", sub_0006E0A0, script_glue_objective_step_by_script, RET_INT, script_writes_decline },
    { 0x000706A0u, "objective_step_by_delay", sub_000706A0, script_glue_objective_step_by_delay, RET_INT, script_writes_decline },
    { 0x0006FE20u, "objective_step_by_gone", sub_0006FE20, script_glue_objective_step_by_gone, RET_INT, script_writes_decline },
    { 0x0006FF20u, "objective_step_by_regions", sub_0006FF20, script_glue_objective_step_by_regions, RET_INT, script_writes_decline },
    { 0x000707C0u, "objective_start", sub_000707C0, script_glue_objective_start, RET_VOID, script_writes_decline },
    { 0x000707E0u, "objective_stop", sub_000707E0, script_glue_objective_stop, RET_VOID, script_writes_decline },
    { 0x00070880u, "mission_switch", sub_00070880, script_glue_mission_switch, RET_VOID, script_writes_decline },
    { 0x00070610u, "delay_objective_set", sub_00070610, script_glue_delay_objective_set, RET_INT, script_writes_decline },
    { 0x00070740u, "mission_push_table", sub_00070740, script_glue_mission_push_table, RET_VOID, script_writes_decline },
    { 0x00070750u, "mission_call", sub_00070750, script_glue_mission_call, RET_VOID, script_writes_decline },
    { 0x000FDA50u, "control_part_call", sub_000FDA50, script_glue_control_part_call, RET_VOID, script_writes_decline },
    { 0x000FE780u, "screen_call", sub_000FE780, script_glue_screen_call, RET_INT, script_writes_decline },
    { 0x000FFC30u, "control_call", sub_000FFC30, script_glue_control_call, RET_INT, script_writes_decline },
    { 0x00114B40u, "named_event_tell", sub_00114B40, script_glue_named_event_tell, RET_VOID, script_writes_decline },
    { 0x001063E0u, "health_natives_bind", sub_001063E0, script_glue_health_natives_bind, RET_VOID, script_writes_decline },
    { 0x00070F90u, "mission_remove_region_marker", sub_00070F90, script_glue_mission_remove_region_marker, RET_INT, script_writes_decline },
    { 0x00122890u, "movie_step", sub_00122890, movie_glue_step, RET_AL, movie_writes_decline },
    { 0x00122950u, "lua_movie_set_volume", sub_00122950, movie_glue_lua_set_volume, RET_INT, movie_writes_decline },
    { 0x00122B50u, "movie_bindings_add", sub_00122B50, movie_glue_bindings_add, RET_VOID, movie_writes_decline },
    { 0x00122CA0u, "film_stop", sub_00122CA0, movie_glue_film_stop, RET_VOID, movie_writes_decline },
    { 0x00122D20u, "film_pictures_release", sub_00122D20, movie_glue_film_pictures_release, RET_VOID, movie_writes_decline },
    { 0x0004F9E0u, "movement_jump_request", sub_0004F9E0, movement_glue_jump_request, RET_VOID, movement_writes_decline },
    { 0x0004F800u, "movement_message", sub_0004F800, movement_glue_message, RET_VOID, movement_writes_decline },
    { 0x0004FC30u, "movement_thrust_step", sub_0004FC30, movement_glue_thrust_step, RET_VOID, movement_writes_decline },
    { 0x0004F5B0u, "movement_supply", sub_0004F5B0, movement_glue_supply, RET_ST0, small_writes_none },
    { 0x00054680u, "movement_owner_move", sub_00054680, movement_glue_owner_move, RET_VOID, movement_writes_decline },
    { 0x000818B0u, "character_move", sub_000818B0, movement_glue_character_move, RET_VOID, movement_owner_writes_decline },
    { 0x00050FC0u, "movement_owner_horiz_speed", sub_00050FC0, movement_glue_owner_horiz_speed, RET_VOID, movement_writes_decline },
    { 0x00054060u, "movement_owner_steer", sub_00054060, movement_glue_owner_steer, RET_VOID, movement_writes_decline },
    { 0x00054200u, "movement_owner_apply", sub_00054200, movement_glue_owner_apply, RET_VOID, movement_writes_decline },
    { 0x00054590u, "movement_owner_lift", sub_00054590, movement_glue_owner_lift, RET_INT, movement_writes_decline },
    { 0x00050C50u, "movement_owner_slow_or_recent", sub_00050C50, movement_glue_owner_slow_or_recent, RET_INT, small_writes_none },
    { 0x00050B80u, "owner_hold_update", sub_00050B80, movement_glue_owner_hold_update, RET_VOID, movement_owner_writes_decline },
    { 0x00050A30u, "movement_choose", sub_00050A30, movement_glue_movement_choose, RET_VOID, movement_owner_writes_decline },
    { 0x00058750u, "hold_body_is_supported", sub_00058750, movement_glue_hold_body_is_supported, RET_AL, movement_writes_hold_body_is_supported },
    { 0x00058730u, "hold_body_before_step", sub_00058730, movement_glue_hold_body_before_step, RET_VOID, movement_owner_writes_decline },
    { 0x00058B80u, "hold_states_step", sub_00058B80, movement_glue_hold_states_step, RET_VOID, movement_owner_writes_decline },
    { 0x00058D20u, "hold_switch", sub_00058D20, movement_glue_hold_switch, RET_VOID, movement_owner_writes_decline },
    { 0x00050A80u, "walking_start_fall", sub_00050A80, movement_owner_glue_walking_start_fall, RET_AL, movement_owner_writes_decline },
    { 0x000510B0u, "walking_before_step", sub_000510B0, movement_owner_glue_walking_before_step, RET_VOID, movement_owner_writes_decline },
    { 0x00052630u, "walking_script_call", sub_00052630, movement_owner_glue_walking_script_call, RET_INT, movement_owner_writes_decline },
    { 0x00057C10u, "two_clips_start", sub_00057C10, movement_owner_glue_two_clips_start, RET_AL, movement_owner_writes_decline },
    { 0x00051BE0u, "movement_owner_feel_ground", sub_00051BE0, movement_owner_glue_feel_ground, RET_VOID, movement_owner_writes_decline },
    { 0x000537E0u, "mover_state_14_message", sub_000537E0, movement_owner_glue_mover_state_14_message, RET_VOID, movement_owner_writes_decline },
    { 0x00053A00u, "mover_state_15_message", sub_00053A00, movement_owner_glue_mover_state_15_message, RET_VOID, movement_owner_writes_decline },
    { 0x00053BF0u, "mover_state_17_message", sub_00053BF0, movement_owner_glue_mover_state_17_message, RET_VOID, movement_owner_writes_decline },
    { 0x000549A0u, "mover_state_e6_message", sub_000549A0, movement_owner_glue_mover_state_e6_message, RET_VOID, movement_owner_writes_decline },
    { 0x00055050u, "mover_state_aa_message", sub_00055050, movement_owner_glue_mover_state_aa_message, RET_VOID, movement_owner_writes_decline },
    { 0x000551D0u, "mover_state_be_message", sub_000551D0, movement_owner_glue_mover_state_be_message, RET_VOID, movement_owner_writes_decline },
    { 0x000553F0u, "mover_state_fa_message", sub_000553F0, movement_owner_glue_mover_state_fa_message, RET_VOID, movement_owner_writes_decline },
    { 0x00055B50u, "mover_state_fe_message", sub_00055B50, movement_owner_glue_mover_state_fe_message, RET_VOID, movement_owner_writes_decline },
    { 0x00057220u, "mover_state_1e_message", sub_00057220, movement_owner_glue_mover_state_1e_message, RET_VOID, movement_owner_writes_decline },
    { 0x00057F90u, "walking_turn_step", sub_00057F90, movement_owner_glue_walking_turn_step, RET_VOID, movement_owner_writes_decline },
    { 0x000585A0u, "bone_fasten", sub_000585A0, movement_owner_glue_bone_fasten, RET_INT, movement_owner_writes_decline },
    { 0x000588C0u, "hold_hear", sub_000588C0, movement_owner_glue_hold_hear, RET_VOID, movement_owner_writes_decline },
    { 0x00058C30u, "hold_make_body", sub_00058C30, movement_glue_hold_make_body, RET_VOID, movement_owner_writes_decline },
    { 0x00058A80u, "hold_after_step", sub_00058A80, movement_glue_hold_after_step, RET_VOID, movement_owner_writes_decline },
    { 0x000586B0u, "hold_place_body", sub_000586B0, movement_glue_hold_place_body, RET_VOID, movement_owner_writes_decline },
    { 0x0004EE40u, "companion_follow", sub_0004EE40, movement_glue_companion_follow, RET_VOID, movement_owner_writes_decline },
    { 0x0008E4E0u, "hover_engine_sound", sub_0008E4E0, movement_glue_hover_engine_sound, RET_VOID, movement_owner_writes_decline },
    { 0x0008E650u, "hover_update", sub_0008E650, movement_glue_hover_update, RET_VOID, movement_owner_writes_decline },
    { 0x0008DF20u, "hover_steer", sub_0008DF20, movement_glue_hover_steer, RET_VOID, movement_owner_writes_decline },
    { 0x00082250u, "mover_velocity", sub_00082250, movement_glue_mover_velocity, RET_VOID, movement_writes_mover_velocity },
    { 0x00082270u, "mover_set_velocity", sub_00082270, movement_glue_mover_set_velocity, RET_VOID, movement_owner_writes_decline },
    { 0x000822B0u, "mover_set_input", sub_000822B0, movement_glue_mover_set_input, RET_VOID, movement_owner_writes_decline },
    { 0x00054B00u, "mover_body", sub_00054B00, movement_glue_mover_body, RET_INT, movement_writes_mover_body },
    { 0x00052070u, "owner_set_velocity", sub_00052070, movement_glue_owner_set_velocity, RET_VOID, movement_owner_writes_decline },
    { 0x00012130u, "body_owner_velocity", sub_00012130, movement_glue_body_owner_velocity, RET_VOID, movement_writes_body_owner_velocity },
    { 0x0008E320u, "mover_measure_ground_speed", sub_0008E320, movement_glue_mover_measure_ground_speed, RET_VOID, movement_writes_mover_measure_ground_speed },
    { 0x001095C0u, "attach_follow_node", sub_001095C0, attach_glue_follow_node, RET_VOID, attach_writes_follow_node },
    { 0x000A2B70u, "attach_follow_plainly", sub_000A2B70, attach_glue_follow_plainly, RET_VOID, attach_writes_follow_node },
    { 0x00086150u, "attach_follow_with_body", sub_00086150, attach_glue_follow_with_body, RET_VOID, attach_writes_decline },
    { 0x00094180u, "emitter_update", sub_00094180, emitters_glue_update_one, RET_VOID, emitters_writes_update_one },
    { 0x00094A90u, "emitters_update", sub_00094A90, emitters_glue_update, RET_VOID, emitters_writes_update },
    { 0x00094170u, "emitter_arm", sub_00094170, emitters_glue_arm_one, RET_VOID, emitters_writes_arm_one },
    { 0x00094AE0u, "emitters_arm", sub_00094AE0, emitters_glue_arm, RET_VOID, emitters_writes_arm },
    { 0x00094270u, "emitter_post_now_if_any", sub_00094270, emitters_glue_post_now_if_any, RET_VOID, emitters_writes_decline },
    { 0x000943E0u, "emitter_names_post", sub_000943E0, emitters_glue_names_post, RET_VOID, emitters_writes_decline },
    { 0x00121AE0u, "particles_start_at_point", sub_00121AE0, emitters_glue_particles_start_at_point, RET_VOID, emitters_writes_particles_start },
    { 0x00121860u, "particles_start_on_ring", sub_00121860, emitters_glue_particles_start_on_ring, RET_VOID, emitters_writes_particles_start },
    { 0x0011F100u, "particle_stream_count", sub_0011F100, emitters_glue_particle_stream_count, RET_INT, emitters_writes_particle_stream_count },
    { 0x0011F220u, "effect_stream_step", sub_0011F220, emitters_glue_effect_stream_step, RET_VOID, emitters_writes_decline },
    { 0x0011F310u, "effect_stream_end_owned", sub_0011F310, emitters_glue_effect_stream_end_owned, RET_VOID, emitters_writes_decline },
    { 0x0011F4C0u, "effect_stream_advance", sub_0011F4C0, emitters_glue_effect_stream_advance, RET_VOID, emitters_writes_decline },
    { 0x00120120u, "bone_emitter_construct", sub_00120120, emitters_glue_bone_emitter_construct, RET_INT, emitters_writes_bone_emitter_construct },
    { 0x00120180u, "bone_emitter_reset", sub_00120180, emitters_glue_bone_emitter_reset, RET_VOID, emitters_writes_bone_emitter_reset },
    { 0x001201C0u, "bone_emitter_place", sub_001201C0, emitters_glue_bone_emitter_place, RET_VOID, emitters_writes_bone_emitter_place },
    { 0x0011AEC0u, "played_effect_take_place", sub_0011AEC0, emitters_glue_played_effect_take_place, RET_VOID, emitters_writes_played_effect_take_place },
    { 0x0011B090u, "played_effect_step", sub_0011B090, emitters_glue_played_effect_step, RET_VOID, emitters_writes_decline },
    { 0x001202D0u, "bone_emitter_start", sub_001202D0, emitters_glue_bone_emitter_start, RET_VOID, emitters_writes_decline },
    { 0x00121D70u, "grid_things_moved", sub_00121D70, emitters_glue_grid_things_moved, RET_VOID, emitters_writes_decline },
    { 0x0011FA30u, "quad_particles_step", sub_0011FA30, emitters_glue_quad_particles_step, RET_VOID, emitters_writes_quad_particles_step },
    { 0x0011E8E0u, "solid_particles_step", sub_0011E8E0, emitters_glue_solid_particles_step, RET_VOID, emitters_writes_solid_particles_step },
    { 0x0011E590u, "solid_particles_make", sub_0011E590, emitters_glue_solid_particles_make, RET_VOID, emitters_writes_solid_particles_make },
    { 0x0011EDC0u, "effect_stream_construct", sub_0011EDC0, emitters_glue_effect_stream_construct, RET_INT, emitters_writes_effect_stream_construct },
    { 0x0011EEC0u, "effect_stream_start", sub_0011EEC0, emitters_glue_effect_stream_start, RET_VOID, emitters_writes_decline },
    { 0x0011F5E0u, "quad_particles_make", sub_0011F5E0, emitters_glue_quad_particles_make, RET_VOID, emitters_writes_quad_particles_make },
    { 0x0011F040u, "effect_stream_make", sub_0011F040, emitters_glue_effect_stream_make, RET_VOID, emitters_writes_decline },
    { 0x0011F3F0u, "effect_stream_flags_set", sub_0011F3F0, emitters_glue_effect_stream_flags_set, RET_VOID, emitters_writes_decline },
    { 0x00028220u, "channel_progress", sub_00028220, anim_channels_glue_progress, RET_ST0, anim_channels_writes_none },
    { 0x0004F470u, "channel_clip_duration", sub_0004F470, anim_channels_glue_clip_duration, RET_ST0, anim_channels_writes_none },
    { 0x0004F4C0u, "channel_set_rate", sub_0004F4C0, anim_channels_glue_set_rate, RET_VOID, anim_channels_writes_set_rate },
    { 0x0004F5C0u, "movement_thrust_band_update", sub_0004F5C0, movement_glue_thrust_band_update, RET_VOID, movement_writes_thrust_band_update },
    { 0x00050300u, "movement_state_sputter", sub_00050300, movement_glue_state_sputter, RET_VOID, movement_state_writes_decline },
    { 0x000504E0u, "movement_state_inactive", sub_000504E0, movement_glue_state_inactive, RET_VOID, movement_state_writes_decline },
    { 0x0004FB50u, "movement_put_away", sub_0004FB50, movement_glue_put_away, RET_VOID, movement_state_writes_decline },
    { 0x0004FBA0u, "movement_shutdown", sub_0004FBA0, movement_glue_shutdown, RET_VOID, movement_state_writes_decline },
    { 0x0004FBF0u, "movement_request_closing", sub_0004FBF0, movement_glue_request_closing, RET_VOID, movement_state_writes_decline },
    { 0x0004F7D0u, "movement_state_closed", sub_0004F7D0, movement_glue_state_closed, RET_VOID, movement_state_writes_decline },
    { 0x0004FFD0u, "movement_state_opening", sub_0004FFD0, movement_glue_state_opening, RET_VOID, movement_state_writes_decline },
    { 0x00050120u, "movement_state_active", sub_00050120, movement_glue_state_active, RET_VOID, movement_state_writes_decline },
    { 0x000503D0u, "movement_state_hit", sub_000503D0, movement_glue_state_hit, RET_VOID, movement_state_writes_decline },
    { 0x000505E0u, "movement_state_closing", sub_000505E0, movement_glue_state_closing, RET_VOID, movement_state_writes_decline },
    { 0x00051270u, "movement_owner_update", sub_00051270, movement_glue_owner_update, RET_VOID, movement_owner_writes_decline },
    { 0x00052950u, "surface_effects_update", sub_00052950, movement_glue_surface_effects_update, RET_VOID, movement_owner_writes_decline },
    { 0x00052DD0u, "blast_start", sub_00052DD0, movement_glue_blast_start, RET_VOID, movement_owner_writes_decline },
    { 0x00052D00u, "blast_below", sub_00052D00, movement_glue_blast_below, RET_VOID, movement_owner_writes_decline },
    { 0x00057D50u, "twist_bones", sub_00057D50, movement_glue_twist_bones, RET_VOID, movement_writes_twist_bones },
    { 0x00051680u, "movement_owner_message", sub_00051680, movement_glue_owner_message, RET_VOID, movement_message_writes_decline },
    { 0x0004F6B0u, "state_request", sub_0004F6B0, powers_glue_state_request, RET_INT, powers_writes_state_request },
    { 0x000991A0u, "state_tick", sub_000991A0, powers_glue_state_tick, RET_VOID, powers_writes_decline },
    { 0x00043BD0u, "object_state_enter", sub_00043BD0, powers_glue_object_state_enter, RET_AL, powers_writes_decline },
    { 0x00097C90u, "begin_target", sub_00097C90, powers_glue_begin_target, RET_AL, powers_writes_decline },
    { 0x0009C380u, "search_found_creature", sub_0009C380, powers_glue_search_found_creature, RET_INT, powers_writes_decline },
    { 0x00097EB0u, "place_is_ahead", sub_00097EB0, powers_glue_place_is_ahead, RET_AL, powers_writes_nothing },
    { 0x00097C10u, "ability_show_in_slot", sub_00097C10, powers_glue_ability_show_in_slot, RET_VOID, powers_writes_decline },
    { 0x00097D20u, "ability_target_changed", sub_00097D20, powers_glue_ability_target_changed, RET_VOID, powers_writes_decline },
    { 0x00097E60u, "ability_hold_target", sub_00097E60, powers_glue_ability_hold_target, RET_VOID, powers_writes_decline },
    { 0x00098050u, "end_target", sub_00098050, powers_glue_end_target, RET_VOID, powers_writes_decline },
    { 0x00098110u, "ability_emitters_post", sub_00098110, powers_glue_ability_emitters_post, RET_VOID, powers_writes_decline },
    { 0x000A0480u, "lock_recently_active", sub_000A0480, powers_glue_lock_recently_active, RET_AL, powers_writes_lock_recently_active },
    { 0x0009EB20u, "abilities_stop", sub_0009EB20, powers_glue_abilities_stop, RET_VOID, powers_writes_decline },
    { 0x0009DE20u, "ability_slot_set", sub_0009DE20, powers_glue_ability_slot_set, RET_AL, powers_writes_decline },
    { 0x0009DF70u, "abilities_fill_up", sub_0009DF70, powers_glue_abilities_fill_up, RET_VOID, powers_writes_abilities_fill_up },
    { 0x0009D440u, "lock_owner_set", sub_0009D440, powers_glue_lock_owner_set, RET_VOID, powers_writes_lock_owner_set },
    { 0x00082310u, "mover_wanted_heading", sub_00082310, powers_glue_mover_wanted_heading, RET_ST0, powers_writes_mover_wanted_heading },
    { 0x00057D20u, "mover_heading_gap", sub_00057D20, powers_glue_mover_heading_gap, RET_ST0, powers_writes_mover_wanted_heading },
    { 0x0009D230u, "charged_ability_message", sub_0009D230, powers_glue_charged_ability_message, RET_VOID, powers_writes_decline },
    { 0x0009F680u, "action_clip_finish", sub_0009F680, powers_glue_action_clip_finish, RET_VOID, powers_writes_decline },
    { 0x0009F850u, "action_state_idle", sub_0009F850, powers_glue_action_state_idle, RET_VOID, powers_writes_decline },
    { 0x0009F640u, "action_clip_start", sub_0009F640, powers_glue_action_clip_start, RET_VOID, powers_writes_decline },
    { 0x0009F300u, "action_state_enter", sub_0009F300, powers_glue_action_state_enter, RET_AL, powers_writes_decline },
    { 0x000A2B00u, "ability_action_change", sub_000A2B00, powers_glue_ability_action_change, RET_VOID, powers_writes_decline },
    { 0x000A1FD0u, "beam_weapon_message", sub_000A1FD0, powers_glue_beam_weapon_message, RET_VOID, powers_writes_decline },
    { 0x00098CE0u, "camera_weapon_message", sub_00098CE0, powers_glue_camera_weapon_message, RET_VOID, powers_writes_decline },
    { 0x0009A150u, "parted_ability_message", sub_0009A150, powers_glue_parted_ability_message, RET_VOID, powers_writes_decline },
    { 0x000A34F0u, "disguise_step", sub_000A34F0, powers_glue_disguise_step, RET_VOID, powers_writes_decline },
    { 0x000A3650u, "disguise_message", sub_000A3650, powers_glue_disguise_message, RET_VOID, powers_writes_decline },
    { 0x000A2D70u, "disguise_button_message", sub_000A2D70, powers_glue_disguise_button_message, RET_VOID, powers_writes_decline },
    { 0x000A6F20u, "weapon_2300c8_message", sub_000A6F20, powers_glue_weapon_2300c8_message, RET_VOID, powers_writes_decline },
    { 0x000A54A0u, "weapon_22fec0_message", sub_000A54A0, powers_glue_weapon_22fec0_message, RET_VOID, powers_writes_decline },
    { 0x000A2680u, "weapon_22fb38_message", sub_000A2680, powers_glue_weapon_22fb38_message, RET_VOID, powers_writes_decline },
    { 0x00097D70u, "drop_lock", sub_00097D70, powers_glue_drop_lock, RET_VOID, powers_writes_decline },
    { 0x0009A6C0u, "lock_try_begin", sub_0009A6C0, powers_glue_lock_try_begin, RET_AL, powers_writes_decline },
    { 0x0009A760u, "lock_end", sub_0009A760, powers_glue_lock_end, RET_VOID, powers_writes_decline },
    { 0x0009A420u, "lock_any_ability_has_target", sub_0009A420, powers_glue_lock_any_ability_has_target, RET_AL, powers_writes_lock_any_ability_has_target },
    { 0x000A19F0u, "scan_goto", sub_000A19F0, powers_glue_scan_goto, RET_VOID, powers_writes_decline },
    { 0x00099120u, "scan_counter", sub_00099120, powers_glue_scan_counter, RET_VOID, powers_writes_decline },
    { 0x00098FA0u, "scan_finish", sub_00098FA0, powers_glue_scan_finish, RET_VOID, powers_writes_decline },
    { 0x0009E510u, "ability_holder_stop", sub_0009E510, powers_glue_ability_holder_stop, RET_VOID, powers_writes_decline },
    { 0x0009D530u, "ability_holder_put", sub_0009D530, powers_glue_ability_holder_put, RET_AL, powers_writes_decline },
    { 0x0009DF10u, "ability_holder_put_named", sub_0009DF10, powers_glue_ability_holder_put_named, RET_AL, powers_writes_decline },
    { 0x0009D3E0u, "ability_slot_may_change", sub_0009D3E0, powers_glue_ability_slot_may_change, RET_AL, powers_writes_decline },
    { 0x0009D380u, "ability_holder_refresh", sub_0009D380, powers_glue_ability_holder_refresh, RET_VOID, powers_writes_decline },
    { 0x0009D2D0u, "slot_rates_take", sub_0009D2D0, powers_glue_slot_rates_take, RET_VOID, powers_writes_slot_rates_take },
    { 0x000A3710u, "ability_put_in_slot", sub_000A3710, powers_glue_ability_put_in_slot, RET_VOID, powers_writes_decline },
    { 0x000A7B60u, "models_ability_put_in_slot", sub_000A7B60, powers_glue_models_ability_put_in_slot, RET_VOID, powers_writes_decline },
    { 0x000A5680u, "model_ability_put_in_slot", sub_000A5680, powers_glue_model_ability_put_in_slot, RET_VOID, powers_writes_decline },
    { 0x000A36C0u, "ability_step_if_in_use", sub_000A36C0, powers_glue_ability_step_if_in_use, RET_VOID, powers_writes_decline },
    { 0x0009C9E0u, "later_scan_end", sub_0009C9E0, powers_glue_later_scan_end, RET_VOID, powers_writes_decline },
    { 0x0009AAE0u, "stepped_weapon_message", sub_0009AAE0, powers_glue_stepped_weapon_message, RET_VOID, powers_writes_decline },
    { 0x000A4B10u, "thought_ability_message", sub_000A4B10, powers_glue_thought_ability_message, RET_VOID, powers_writes_decline },
    { 0x000A1510u, "beam_ability_message", sub_000A1510, powers_glue_beam_ability_message, RET_VOID, powers_writes_decline },
    { 0x0009C570u, "later_scan_message", sub_0009C570, powers_glue_later_scan_message, RET_VOID, powers_writes_decline },
    { 0x0009A510u, "lock_state_idle", sub_0009A510, powers_glue_lock_state_idle, RET_VOID, powers_writes_decline },
    { 0x0009A380u, "lock_ability_use", sub_0009A380, powers_glue_lock_ability_use, RET_VOID, powers_writes_decline },
    { 0x0009A2F0u, "lock_candidate_take", sub_0009A2F0, powers_glue_lock_candidate_take, RET_AL, powers_writes_decline },
    { 0x0009A290u, "lock_slots_fill", sub_0009A290, powers_glue_lock_slots_fill, RET_VOID, powers_writes_decline },
    { 0x00098F30u, "locked_ability_use_on", sub_00098F30, powers_glue_locked_ability_use_on, RET_AL, powers_writes_decline },
    { 0x00098EE0u, "locked_ability_target_done", sub_00098EE0, powers_glue_locked_ability_target_done, RET_VOID, powers_writes_decline },
    { 0x0009A670u, "lock_ability_reset", sub_0009A670, powers_glue_lock_ability_reset, RET_VOID, powers_writes_decline },
    { 0x000A1A30u, "scan_end", sub_000A1A30, powers_glue_scan_end, RET_VOID, powers_writes_decline },
    { 0x000A3C90u, "scan_try_begin", sub_000A3C90, powers_glue_scan_try_begin, RET_AL, powers_writes_decline },
    { 0x000A1320u, "scan_target_handle", sub_000A1320, powers_glue_scan_target_handle, RET_INT, powers_writes_scan_target_handle },
    { 0x000A3750u, "creature_ability_target", sub_000A3750, powers_glue_creature_ability_target, RET_INT, powers_writes_ability_target_found },
    { 0x000A5800u, "pk_ability_target", sub_000A5800, powers_glue_pk_ability_target, RET_INT, powers_writes_ability_target_found },
    { 0x0009A7E0u, "lock_ability_construct", sub_0009A7E0, powers_glue_lock_ability_construct, RET_INT, powers_writes_decline },
    { 0x000A5F70u, "pk_table_row", sub_000A5F70, powers_glue_pk_table_row, RET_INT, powers_writes_none },
    { 0x000A5790u, "thing_pk_carrier", sub_000A5790, powers_glue_thing_pk_carrier, RET_INT, powers_writes_none },
    { 0x000A5740u, "pk_ask_character", sub_000A5740, powers_glue_pk_ask_character, RET_INT, powers_writes_decline },
    { 0x000A5720u, "pk_activity_name", sub_000A5720, powers_glue_pk_activity_name, RET_INT, powers_writes_none },
    { 0x0009A280u, "lock_mode_count", sub_0009A280, powers_glue_lock_mode_count, RET_INT, powers_writes_none },
    { 0x0009A270u, "lock_mode_allows", sub_0009A270, powers_glue_lock_mode_allows, RET_INT, powers_writes_none },
    { 0x0010E9E0u, "pool_from_range", sub_0010E9E0, health_glue_pool_from_range, RET_INT, health_writes_pool_from_range },
    { 0x00085750u, "health_state_until_spent", sub_00085750, health_glue_state_until_spent, RET_VOID, health_writes_decline },
    { 0x00085710u, "health_states_message", sub_00085710, health_glue_states_message, RET_VOID, health_writes_decline },
    { 0x000857F0u, "health_mending_update", sub_000857F0, health_glue_mending_update, RET_VOID, health_writes_decline },
    { 0x00086250u, "player_health_bar_reset", sub_00086250, health_glue_player_health_bar_reset, RET_VOID, health_writes_decline },
    { 0x00085A60u, "player_health_mend", sub_00085A60, health_glue_player_health_mend, RET_VOID, health_writes_decline },
    { 0x00085720u, "player_health_hit", sub_00085720, health_glue_player_health_hit, RET_VOID, health_writes_decline },
    { 0x00085E90u, "health_mending_leave", sub_00085E90, health_glue_mending_leave, RET_VOID, health_writes_decline },
    { 0x00085FE0u, "health_mending_enter", sub_00085FE0, health_glue_mending_enter, RET_VOID, health_writes_decline },
    { 0x00011270u, "character_do_away", sub_00011270, health_glue_character_do_away, RET_INT, health_writes_decline },
    { 0x000427D0u, "damage_model_dismantle", sub_000427D0, health_glue_damage_model_dismantle, RET_VOID, health_writes_decline },
    { 0x00043270u, "building_destroy", sub_00043270, health_glue_building_destroy, RET_VOID, health_writes_decline },
    { 0x000439A0u, "building_effects_sound", sub_000439A0, health_glue_building_effects_sound, RET_VOID, health_writes_decline },
    { 0x00044A10u, "building_restore", sub_00044A10, health_glue_building_restore, RET_VOID, health_writes_decline },
    { 0x00048FD0u, "buildings_set", sub_00048FD0, health_glue_buildings_set, RET_VOID, health_writes_decline },
    { 0x00049320u, "buildings_keep_function", sub_00049320, health_glue_buildings_keep_function, RET_VOID, health_writes_decline },
    { 0x00049CE0u, "buildings_step", sub_00049CE0, health_glue_buildings_step, RET_VOID, health_writes_decline },
    { 0x0004AFE0u, "building_effect_release", sub_0004AFE0, health_glue_building_effect_release, RET_VOID, health_writes_decline },
    { 0x00043640u, "building_body_set", sub_00043640, health_glue_building_body_set, RET_VOID, health_writes_decline },
    { 0x0004ADC0u, "effect_body_make", sub_0004ADC0, health_glue_effect_body_make, RET_VOID, health_writes_decline },
    { 0x0004B740u, "blast_body_make", sub_0004B740, health_glue_blast_body_make, RET_VOID, health_writes_decline },
    { 0x00042C70u, "damage_model_states", sub_00042C70, health_glue_damage_model_states, RET_INT, health_writes_only_reads },
    { 0x000433B0u, "health_ratio", sub_000433B0, health_glue_health_ratio, RET_ST0, health_writes_only_reads },
    { 0x000A0AB0u, "lockon_update", sub_000A0AB0, lockon_glue_update, RET_VOID, lockon_writes_decline },
    { 0x0009FFF0u, "lockon_set_mode", sub_0009FFF0, lockon_glue_set_mode, RET_VOID, lockon_writes_decline },
    { 0x0009FF70u, "lockon_select", sub_0009FF70, lockon_glue_select, RET_VOID, lockon_writes_decline },
    { 0x0009FED0u, "lockon_clear", sub_0009FED0, lockon_glue_clear, RET_VOID, lockon_writes_decline },
    { 0x000A0120u, "lock_candidate_ok", sub_000A0120, targeting_glue_candidate_ok, RET_AL, targeting_writes_candidate_ok },
    { 0x000A04E0u, "candidates_sort", sub_000A04E0, targeting_glue_candidates_sort, RET_VOID, targeting_writes_candidates_sort },
    { 0x001101D0u, "target_within_range", sub_001101D0, targeting_glue_target_within_range, RET_INT, targeting_writes_none },
    { 0x001104A0u, "targets_gather", sub_001104A0, targeting_glue_targets_gather, RET_VOID, targeting_writes_targets_gather },
    { 0x00096CF0u, "pick_unplayed", sub_00096CF0, sounds_glue_pick_unplayed, RET_INT, sounds_writes_pick_unplayed },
    { 0x000D1790u, "cue_spread_sample", sub_000D1790, sounds_glue_cue_spread_sample, RET_ST0, sounds_writes_cue_sample },
    { 0x000D3FC0u, "repeating_sound_update", sub_000D3FC0, sounds_glue_repeating_sound_update, RET_VOID, sounds_writes_repeating_sound_update },
    { 0x000CFF20u, "distance_fade", sub_000CFF20, sounds_glue_distance_fade, RET_ST0, sounds_writes_distance_fade },
    { 0x000D3730u, "sound_zones_update", sub_000D3730, sounds_glue_sound_zones_update, RET_VOID, sounds_writes_decline },
    { 0x000D17C0u, "cue_floor_blend_sample", sub_000D17C0, sounds_glue_cue_floor_blend_sample, RET_ST0, sounds_writes_cue_sample },
    { 0x00107C00u, "object_cue_play_once", sub_00107C00, sounds_glue_object_cue_play_once, RET_VOID, sounds_writes_decline },
    { 0x0003C120u, "cue_repeater_ask", sub_0003C120, sounds_glue_cue_repeater_ask, RET_VOID, sounds_writes_decline },
    { 0x0003BFF0u, "cue_repeater_step", sub_0003BFF0, sounds_glue_cue_repeater_step, RET_VOID, sounds_writes_decline },
    { 0x0003A940u, "vehicle_show_start", sub_0003A940, sounds_glue_vehicle_show_start, RET_VOID, sounds_writes_decline },
    { 0x0003B490u, "vehicle_engine_step", sub_0003B490, sounds_glue_vehicle_engine_step, RET_VOID, sounds_writes_decline },
    { 0x0003B020u, "vehicle_tires_step", sub_0003B020, sounds_glue_vehicle_tires_step, RET_VOID, sounds_writes_decline },
    { 0x0003AF20u, "vehicle_horn_step", sub_0003AF20, sounds_glue_vehicle_horn_step, RET_VOID, sounds_writes_decline },
    { 0x00107CC0u, "object_cue_start", sub_00107CC0, sounds_glue_object_cue_start, RET_AL, sounds_writes_decline },
    { 0x00107C40u, "cue_play_from", sub_00107C40, sounds_glue_cue_play_from, RET_INT, sounds_writes_cue_play_from },
    { 0x000D1890u, "cue_play_at", sub_000D1890, sounds_glue_cue_play_at, RET_INT, sounds_writes_cue_play_at },
    { 0x00113E60u, "music_play_cue", sub_00113E60, sounds_glue_music_play_cue, RET_VOID, sounds_writes_decline },
    { 0x00108360u, "has_cue_for", sub_00108360, sounds_glue_has_cue_for, RET_AL, sounds_writes_has_cue_for },
    { 0x00108960u, "cues_play_all", sub_00108960, sounds_glue_cues_play_all, RET_VOID, sounds_writes_decline },
    { 0x001089F0u, "cue_play_first", sub_001089F0, sounds_glue_cue_play_first, RET_AL, sounds_writes_decline },
    { 0x000D17F0u, "cue_pick", sub_000D17F0, sounds_glue_cue_pick, RET_INT, sounds_writes_cue_pick },
    { 0x00097200u, "thought_lookup", sub_00097200, sounds_glue_thought_lookup, RET_AL, sounds_writes_thought_lookup },
    { 0x00097400u, "script_thoughts", sub_00097400, sounds_glue_script_thoughts, RET_INT, sounds_writes_decline },
    { 0x00063320u, "progression_step", sub_00063320, progression_glue_step, RET_VOID, progression_writes_decline },
    { 0x00063510u, "progression_event", sub_00063510, progression_glue_event, RET_INT, progression_writes_decline },
    { 0x00063580u, "progression_name", sub_00063580, progression_glue_name, RET_INT, progression_writes_decline },
    { 0x000122F0u, "health_set_clamped", sub_000122F0, health_glue_set_clamped, RET_INT, health_writes_pool_and_arg },
    { 0x000122E0u, "character_set_health", sub_000122E0, health_glue_character_set_health, RET_INT, health_writes_character_set_health },
    { 0x000120B0u, "damage_health_is_empty", sub_000120B0, health_glue_damage_health_is_empty, RET_INT, small_writes_none },
    { 0x0008C3B0u, "damage_type_flag_while_alive", sub_0008C3B0, health_glue_damage_type_flag_while_alive, RET_INT, small_writes_none },
    { 0x0008C160u, "damage_type_exempts", sub_0008C160, health_glue_damage_type_exempts, RET_INT, small_writes_none },
    { 0x00106280u, "health_change", sub_00106280, health_glue_change, RET_INT, health_writes_pool },
    { 0x00029B30u, "nothing", sub_00029B30, small_glue_nothing, RET_VOID, small_writes_none },
    { 0x000DAAF0u, "global_250b6c_field_24", sub_000DAAF0, small_glue_global_250b6c_field_24, RET_INT, small_writes_none },
    { 0x000E4470u, "script_release_front_buffer", sub_000E4470, small_glue_script_release_front_buffer, RET_INT, small_writes_decline },
    { 0x000E4490u, "script_disable_back_buffer", sub_000E4490, small_glue_script_disable_back_buffer, RET_INT, small_writes_decline },
    { 0x000E44A0u, "script_clear_color_buffer", sub_000E44A0, small_glue_script_clear_color_buffer, RET_INT, small_writes_script_clear_color_buffer },
    { 0x000E4B30u, "script_register_debug", sub_000E4B30, small_glue_script_register_debug, RET_VOID, small_writes_decline },
    { 0x000E44C0u, "script_register_buffers", sub_000E44C0, small_glue_script_register_buffers, RET_VOID, small_writes_decline },
    { 0x000E4320u, "script_register_light", sub_000E4320, small_glue_script_register_light, RET_VOID, small_writes_decline },
    { 0x000E3E20u, "script_register_fog", sub_000E3E20, small_glue_script_register_fog, RET_VOID, small_writes_decline },
    { 0x000DDA00u, "script_register_driver_more", sub_000DDA00, small_glue_script_register_driver_more, RET_VOID, small_writes_decline },
    { 0x000DCF00u, "script_register_driver", sub_000DCF00, small_glue_script_register_driver, RET_VOID, small_writes_decline },
    { 0x000DDC10u, "script_driver_call", sub_000DDC10, small_glue_script_driver_call, RET_INT, small_writes_decline },
    { 0x000E3C00u, "script_set_gamma_ramp", sub_000E3C00, small_glue_script_set_gamma_ramp, RET_INT, small_writes_decline },
    { 0x000E3BE0u, "script_set_frame", sub_000E3BE0, small_glue_script_set_frame, RET_INT, small_writes_decline },
    { 0x000E3AF0u, "script_get_video_mode", sub_000E3AF0, small_glue_script_get_video_mode, RET_INT, small_writes_decline },
    { 0x000E3980u, "script_get_screen_ratio", sub_000E3980, small_glue_script_get_screen_ratio, RET_INT, small_writes_decline },
    { 0x000DAAE0u, "title_run", sub_000DAAE0, small_glue_title_run, RET_VOID, small_writes_decline },
    { 0x000E5850u, "title_ask_about", sub_000E5850, small_glue_title_ask_about, RET_INT, small_writes_title_ask_about },
    { 0x000D9C20u, "console_language", sub_000D9C20, small_glue_console_language, RET_INT, small_writes_none },
    { 0x000D8400u, "region_date_format", sub_000D8400, small_glue_region_date_format, RET_INT, small_writes_none },
    { 0x000D8340u, "date_write", sub_000D8340, small_glue_date_write, RET_INT, small_writes_decline },
    { 0x000D9C30u, "region_for_scripts", sub_000D9C30, small_glue_region_for_scripts, RET_INT, small_writes_none },
    { 0x000D80B0u, "memory_largest_piece", sub_000D80B0, small_glue_memory_largest_piece, RET_INT, small_writes_decline },
    { 0x000D9FA0u, "disc_file_read", sub_000D9FA0, small_glue_disc_file_read, RET_INT, small_writes_decline },
    { 0x000DA000u, "disc_file_seek", sub_000DA000, small_glue_disc_file_seek, RET_AL, small_writes_decline },
    { 0x000DA020u, "disc_file_size", sub_000DA020, small_glue_disc_file_size, RET_INT, small_writes_decline },
    { 0x000DA030u, "disc_file_open", sub_000DA030, small_glue_disc_file_open, RET_AL, small_writes_decline },
    { 0x000DA0F0u, "disc_file_close", sub_000DA0F0, small_glue_disc_file_close, RET_AL, small_writes_decline },
    { 0x000DA8D0u, "thread_event_create", sub_000DA8D0, small_glue_thread_event_create, RET_AL, small_writes_decline },
    { 0x000DA950u, "thread_event_construct", sub_000DA950, small_glue_thread_event_construct, RET_INT, small_writes_decline },
    { 0x000DABB0u, "title_note_start", sub_000DABB0, small_glue_title_note_start, RET_VOID, small_writes_decline },
    { 0x000DA920u, "thread_event_wait", sub_000DA920, small_glue_thread_event_wait, RET_AL, small_writes_decline },
    { 0x000D9B10u, "object_250b00_create", sub_000D9B10, small_glue_object_250b00_create, RET_VOID, small_writes_decline },
    { 0x000D4270u, "rng_next", sub_000D4270, rng_glue_next, RET_INT, rng_writes },
    { 0x000D4740u, "vec2_add", sub_000D4740, vecmath_glue_vec2_add, RET_INT, vecmath_writes_ecx_vec2 },
    { 0x000D4860u, "vec4_sub", sub_000D4860, vecmath_glue_vec4_sub, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x000D47B0u, "vec3_add_to", sub_000D47B0, vecmath_glue_vec3_add_to, RET_VOID, vecmath_writes_ecx_vec },
    { 0x000D47E0u, "vec4_add_to", sub_000D47E0, vecmath_glue_vec4_add_to, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x000D48A0u, "vec2_sub_from", sub_000D48A0, vecmath_glue_vec2_sub_from, RET_VOID, vecmath_writes_ecx_vec2 },
    { 0x000D48C0u, "vec3_sub_from", sub_000D48C0, vecmath_glue_vec3_sub_from, RET_VOID, vecmath_writes_ecx_vec },
    { 0x000D49E0u, "vec2_scale", sub_000D49E0, vecmath_glue_vec2_scale, RET_VOID, vecmath_writes_ecx_vec2 },
    { 0x000D4A50u, "vec4_scale", sub_000D4A50, vecmath_glue_vec4_scale, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x000D4A90u, "vec3_scale_by", sub_000D4A90, vecmath_glue_vec3_scale_by, RET_VOID, vecmath_writes_ecx_vec },
    { 0x000D4AD0u, "vec4_scale_by", sub_000D4AD0, vecmath_glue_vec4_scale_by, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x000D4080u, "float_to_int_chop", sub_000D4080, vecmath_glue_float_to_int_chop, RET_INT, vecmath_writes_control_scratch },
    { 0x000D4110u, "float_to_int_nearest", sub_000D4110, vecmath_glue_float_to_int_nearest, RET_INT, vecmath_writes_control_scratch },
    { 0x000D4150u, "x87_cos", sub_000D4150, vecmath_glue_fcos, RET_ST0, vecmath_writes_none },
    { 0x000D4B60u, "vec4_add_scaled", sub_000D4B60, vecmath_glue_vec4_add_scaled, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x000D4BC0u, "vec2_lerp", sub_000D4BC0, vecmath_glue_vec2_lerp, RET_INT, vecmath_writes_ecx_vec2 },
    { 0x000D4C10u, "vec3_lerp", sub_000D4C10, vecmath_glue_vec3_lerp, RET_INT, vecmath_writes_ecx_vec },
    { 0x000D4C70u, "vec4_lerp", sub_000D4C70, vecmath_glue_vec4_lerp, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x000D4E80u, "vec2_length_sq", sub_000D4E80, vecmath_glue_vec2_length_sq, RET_ST0, vecmath_writes_none },
    { 0x000D5070u, "vec3_cross", sub_000D5070, vecmath_glue_vec3_cross, RET_INT, vecmath_writes_ecx_vec },
    { 0x000D50D0u, "vec3_min", sub_000D50D0, vecmath_glue_vec3_min, RET_INT, vecmath_writes_ecx_vec },
    { 0x000D5120u, "vec3_max", sub_000D5120, vecmath_glue_vec3_max, RET_INT, vecmath_writes_ecx_vec },
    { 0x000D5170u, "vec3_clamp", sub_000D5170, vecmath_glue_vec3_clamp, RET_VOID, vecmath_writes_ecx_vec },
    { 0x000D60A0u, "mat4_set_identity", sub_000D60A0, vecmath_glue_mat4_set_identity, RET_VOID, vecmath_writes_ecx_mat4 },
    { 0x000D51D0u, "mem_fill", sub_000D51D0, memstr_glue_fill, RET_INT, memstr_writes_fill_copy },
    { 0x000D5200u, "mem_copy", sub_000D5200, memstr_glue_copy, RET_INT, memstr_writes_fill_copy },
    { 0x000D5220u, "str_length", sub_000D5220, memstr_glue_length, RET_INT, memstr_writes_none },
    { 0x000D5280u, "str_copy", sub_000D5280, memstr_glue_str_copy, RET_INT, memstr_writes_str_copy },
    { 0x000D52F0u, "str_find_char", sub_000D52F0, memstr_glue_str_find_char, RET_INT, memstr_writes_none },
    { 0x000D52C0u, "str_append", sub_000D52C0, memstr_glue_str_append, RET_INT, memstr_writes_str_append },
    { 0x000D6100u, "mat4_copy", sub_000D6100, memstr_glue_copy64, RET_INT, memstr_writes_copy64 },
    { 0x000D6830u, "vec3_transform_direction", sub_000D6830, matrix_glue_transform_direction, RET_INT, matrix_writes_vec3 },
    { 0x000D68C0u, "vec3_transform_point", sub_000D68C0, matrix_glue_transform_point, RET_INT, matrix_writes_vec3 },
    { 0x000D58C0u, "quat_to_mat4", sub_000D58C0, matrix_glue_quat_to_mat4, RET_VOID, matrix_writes_mat4 },
    { 0x000D5FD0u, "mat4_from_quat_scale_pos", sub_000D5FD0, matrix_glue_from_quat_scale_pos, RET_INT, matrix_writes_mat4 },
    { 0x0011A920u, "world_matrix_refresh", sub_0011A920, matrix_glue_world_matrix_refresh, RET_INT, matrix_writes_world_matrix_refresh },
    { 0x000D5D30u, "vec3_rotate_by_quat", sub_000D5D30, matrix_glue_rotate_by_quat, RET_INT, matrix_writes_vec3 },
    { 0x000D64A0u, "mat4_multiply_transposed", sub_000D64A0, matrix_glue_multiply_transposed, RET_INT, matrix_writes_mat4 },
    { 0x000D4520u, "fast_acos", sub_000D4520, vecmath_glue_acos, RET_ST0, vecmath_writes_none },
    { 0x000D4660u, "fast_asin", sub_000D4660, vecmath_glue_asin, RET_ST0, vecmath_writes_none },
    { 0x0007B770u, "held_angle", sub_0007B770, vecmath_glue_held_angle, RET_ST0, vecmath_writes_none },
    { 0x000D4680u, "vec2_angle", sub_000D4680, vecmath_glue_vec2_angle, RET_ST0, vecmath_writes_none },
    { 0x00032770u, "orientation_pitch", sub_00032770, vecmath_glue_orientation_pitch, RET_ST0, vecmath_writes_none },
    { 0x000D44F0u, "fast_tan", sub_000D44F0, vecmath_glue_tan, RET_ST0, vecmath_writes_none },
    { 0x000D4E10u, "vec2_length", sub_000D4E10, vecmath_glue_vec2_length, RET_ST0, vecmath_writes_none },
    { 0x000D4EF0u, "vec3_distance", sub_000D4EF0, vecmath_glue_vec3_distance, RET_ST0, vecmath_writes_none },
    { 0x000D4FD0u, "vec2_normalize", sub_000D4FD0, vecmath_glue_vec2_normalize, RET_VOID, vecmath_writes_ecx_vec2 },
    { 0x000D5CC0u, "quat_normalize", sub_000D5CC0, vecmath_glue_quat_normalize, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x000D6960u, "mat4_transpose", sub_000D6960, vecmath_glue_mat4_transpose, RET_INT, vecmath_writes_ecx_mat4 },
    { 0x000D41C0u, "float_ceil", sub_000D41C0, vecmath_glue_ceil, RET_ST0, vecmath_writes_none },
    { 0x000D41E0u, "float_floor", sub_000D41E0, vecmath_glue_floor, RET_ST0, vecmath_writes_none },
    { 0x00139AF0u, "float_to_integer", sub_00139AF0, vecmath_glue_float_to_integer, RET_INT, vecmath_writes_none },
    { 0x000D4210u, "acos_clamped", sub_000D4210, vecmath_glue_acos_clamped, RET_ST0, vecmath_writes_none },
    { 0x000B8770u, "acos_or_end", sub_000B8770, vecmath_glue_acos_or_end, RET_ST0, vecmath_writes_none },
    { 0x000D4390u, "build_trig_tables", sub_000D4390, vecmath_glue_build_trig_tables, RET_VOID, vecmath_writes_trig_tables },
    { 0x000FBCB0u, "global_285da4", sub_000FBCB0, small_glue_global_285da4, RET_INT, small_writes_none },
    { 0x000D8110u, "context_current", sub_000D8110, objects_glue_context_current, RET_INT, small_writes_none },
    { 0x00041730u, "set_first_to_one", sub_00041730, small_glue_set_first_to_one, RET_INT, small_writes_ecx_4 },
    { 0x0003A390u, "set_value", sub_0003A390, small_glue_set_value, RET_VOID, small_writes_value_slot },
    { 0x00111440u, "construct_229c38", sub_00111440, small_glue_construct_229c38, RET_INT, small_writes_ecx_8 },
    { 0x00050940u, "input_message_init", sub_00050940, small_glue_input_message_init, RET_INT, small_writes_input_message },
    { 0x000D52A0u, "str_copy_bounded", sub_000D52A0, memstr_glue_str_copy_bounded, RET_INT, memstr_writes_fill_copy },
    { 0x0015D300u, "copy_six_vectors", sub_0015D300, memstr_glue_copy_six_vectors, RET_INT, memstr_writes_copy_six_vectors },
    { 0x000DC680u, "label_set_once", sub_000DC680, memstr_glue_label_set_once, RET_VOID, memstr_writes_label_set_once },
    { 0x00059E30u, "hashed_name64_set", sub_00059E30, memstr_glue_hashed_name64_set, RET_INT, memstr_writes_hashed_name64_set },
    { 0x000DC0F0u, "package_path_build", sub_000DC0F0, memstr_glue_package_path_build, RET_INT, memstr_writes_package_path_build },
    { 0x000D8120u, "context_push", sub_000D8120, objects_glue_context_push, RET_INT, objects_writes_context },
    { 0x000D8220u, "game_memory_make", sub_000D8220, objects_glue_game_memory_make, RET_VOID, objects_writes_decline },
    { 0x000D8160u, "context_pop", sub_000D8160, objects_glue_context_pop, RET_INT, objects_writes_context },
    { 0x00089840u, "global_249ae4", sub_00089840, objects_glue_global_249ae4, RET_INT, objects_writes_none },
    { 0x00132020u, "global_286884_field_0", sub_00132020, objects_glue_global_286884_field_0, RET_INT, objects_writes_none },
    { 0x00132050u, "global_286884_field_c", sub_00132050, objects_glue_global_286884_field_c, RET_INT, objects_writes_none },
    { 0x000D8330u, "clock_milliseconds", sub_000D8330, objects_glue_clock_milliseconds, RET_INT, objects_writes_none },
    { 0x000FBC30u, "part_wait_over", sub_000FBC30, timing_glue_part_wait_over, RET_AL, timing_writes_part_wait_over },
    { 0x000FBC00u, "part_wait", sub_000FBC00, timing_glue_part_wait, RET_VOID, timing_writes_decline },
    { 0x000D8300u, "game_clock_read", sub_000D8300, timing_glue_game_clock_read, RET_VOID, timing_writes_decline },
    { 0x000BAF50u, "attached_byte_29", sub_000BAF50, objects_glue_attached_byte_29, RET_INT, objects_writes_arg0_byte },
    { 0x0012CFE0u, "source_vector_or_default", sub_0012CFE0, objects_glue_source_vector_or_default, RET_INT, objects_writes_vec3_arg0 },
    { 0x000804A0u, "object_class_check_unless_flagged", sub_000804A0, objects_glue_object_class_check_unless_flagged, RET_INT, objects_writes_none },
    { 0x001083B0u, "scale_record_tick", sub_001083B0, objects_glue_scale_record_tick, RET_VOID, objects_writes_scale_record_tick },
    { 0x0009F6C0u, "state_shown", sub_0009F6C0, objects_glue_state_shown, RET_VOID, objects_writes_decline },
    { 0x0009F790u, "weapon_activating_message", sub_0009F790, objects_glue_weapon_activating_message, RET_VOID, objects_writes_decline },
    { 0x00059140u, "player_borrow", sub_00059140, objects_glue_player_borrow, RET_VOID, objects_writes_decline },
    { 0x000591F0u, "level_film_begin", sub_000591F0, objects_glue_level_film_begin, RET_VOID, objects_writes_decline },
    { 0x00059260u, "level_film_end", sub_00059260, objects_glue_level_film_end, RET_VOID, objects_writes_decline },
    { 0x0006B870u, "nearness_thing_set_state", sub_0006B870, objects_glue_nearness_thing_set_state, RET_VOID, objects_writes_decline },
    { 0x00058630u, "clip_movement_put_away", sub_00058630, objects_glue_clip_movement_put_away, RET_VOID, objects_writes_decline },
    { 0x0006B280u, "switched_object_set", sub_0006B280, objects_glue_switched_object_set, RET_VOID, objects_writes_decline },
    { 0x0006AF20u, "places_message", sub_0006AF20, objects_glue_places_message, RET_VOID, objects_writes_decline },
    { 0x000685A0u, "near_paths_update", sub_000685A0, objects_glue_near_paths_update, RET_VOID, objects_writes_decline },
    { 0x000884D0u, "turn_taking_step", sub_000884D0, objects_glue_turn_taking_step, RET_VOID, objects_writes_decline },
    { 0x000115F0u, "owner_animator_tick", sub_000115F0, objects_glue_owner_animator_tick, RET_VOID, objects_writes_owner_animator_tick },
    { 0x00019410u, "carried_model_step", sub_00019410, objects_glue_carried_model_step, RET_VOID, objects_writes_carried_model_step },
    { 0x0004B5B0u, "effect_model_step", sub_0004B5B0, objects_glue_effect_model_step, RET_VOID, objects_writes_effect_model_step },
    { 0x00108EA0u, "register_child_object", sub_00108EA0, objects_glue_register_child_object, RET_AL, objects_writes_register_child_object },
    { 0x0001AA10u, "clip_sequence_start_step", sub_0001AA10, objects_glue_clip_sequence_start_step, RET_VOID, objects_writes_decline },
    { 0x0001AB70u, "clip_sequence_start", sub_0001AB70, objects_glue_clip_sequence_start, RET_VOID, objects_writes_decline },
    { 0x0001A880u, "clip_sequence_message", sub_0001A880, objects_glue_clip_sequence_message, RET_VOID, objects_writes_decline },
    { 0x00018AC0u, "sequence_host_hear", sub_00018AC0, objects_glue_sequence_host_hear, RET_VOID, objects_writes_decline },
    { 0x00018A40u, "character_play_sequence", sub_00018A40, objects_glue_character_play_sequence, RET_AL, objects_writes_decline },
    { 0x00035610u, "turning_motion_finish", sub_00035610, objects_glue_turning_motion_finish, RET_INT, objects_writes_decline },
    { 0x00013FC0u, "wheel_contact", sub_00013FC0, objects_glue_wheel_contact, RET_INT, objects_writes_decline },
    { 0x00017F80u, "near_player_step", sub_00017F80, objects_glue_near_player_step, RET_VOID, objects_writes_decline },
    { 0x000180A0u, "aim_head", sub_000180A0, objects_glue_aim_head, RET_VOID, objects_writes_decline },
    { 0x000183E0u, "aim_body", sub_000183E0, objects_glue_aim_body, RET_VOID, objects_writes_decline },
    { 0x00018A90u, "character_sequence_answer", sub_00018A90, objects_glue_character_sequence_answer, RET_INT, objects_writes_decline },
    { 0x0001A270u, "character_parts_remake", sub_0001A270, objects_glue_character_parts_remake, RET_VOID, objects_writes_decline },
    { 0x0001A6B0u, "character_parts_step", sub_0001A6B0, objects_glue_character_parts_step, RET_VOID, objects_writes_decline },
    { 0x0001AD50u, "clip_sequence_hear", sub_0001AD50, objects_glue_clip_sequence_hear, RET_VOID, objects_writes_decline },
    { 0x0001B1C0u, "placed_state_enter", sub_0001B1C0, objects_glue_placed_state_enter, RET_VOID, objects_writes_decline },
    { 0x0001B260u, "placed_state_leave", sub_0001B260, objects_glue_placed_state_leave, RET_VOID, objects_writes_decline },
    { 0x000215A0u, "turn_state_step", sub_000215A0, objects_glue_turn_state_step, RET_VOID, objects_writes_decline },
    { 0x00033D20u, "vehicle_motion_step", sub_00033D20, objects_glue_vehicle_motion_step, RET_VOID, objects_writes_decline },
    { 0x0003B7D0u, "vehicle_smoke_step", sub_0003B7D0, objects_glue_vehicle_smoke_step, RET_VOID, objects_writes_decline },
    { 0x0003B9A0u, "vehicle_dust_step", sub_0003B9A0, objects_glue_vehicle_dust_step, RET_VOID, objects_writes_decline },
    { 0x000417D0u, "given_place", sub_000417D0, objects_glue_given_place, RET_INT, objects_writes_given_place },
    { 0x00026710u, "sequence_answer_zero", sub_00026710, objects_glue_sequence_answer_zero, RET_VOID, objects_writes_decline },
    { 0x00028290u, "three_clip_state_enter", sub_00028290, objects_glue_three_clip_state_enter, RET_INT, objects_writes_decline },
    { 0x00028AB0u, "three_clip_state_step", sub_00028AB0, objects_glue_three_clip_state_step, RET_VOID, objects_writes_decline },
    { 0x0002FB40u, "crowd_places_clear", sub_0002FB40, objects_glue_crowd_places_clear, RET_VOID, objects_writes_decline },
    { 0x0002FD50u, "crowd_add", sub_0002FD50, objects_glue_crowd_add, RET_VOID, objects_writes_decline },
    { 0x0002F950u, "crowd_hear", sub_0002F950, objects_glue_crowd_hear, RET_VOID, objects_writes_decline },
    { 0x0002FBC0u, "crowd_switch", sub_0002FBC0, objects_glue_crowd_switch, RET_VOID, objects_writes_decline },
    { 0x0001B500u, "ability_say", sub_0001B500, objects_glue_ability_say, RET_VOID, objects_writes_decline },
    { 0x0001B670u, "ability_step", sub_0001B670, objects_glue_ability_step, RET_VOID, objects_writes_decline },
    { 0x000178E0u, "character_show_hurt", sub_000178E0, objects_glue_character_show_hurt, RET_VOID, objects_writes_decline },
    { 0x00012D40u, "character_body_make", sub_00012D40, objects_glue_character_body_make, RET_VOID, objects_writes_decline },
    { 0x00017B60u, "character_take_other_body", sub_00017B60, objects_glue_character_take_other_body, RET_VOID, objects_writes_decline },
    { 0x00014370u, "character_box_make", sub_00014370, objects_glue_character_box_make, RET_VOID, objects_writes_decline },
    { 0x0002FE20u, "crowd_destroy", sub_0002FE20, objects_glue_crowd_destroy, RET_VOID, objects_writes_decline },
    { 0x0002F350u, "crowd_labels_draw", sub_0002F350, objects_glue_crowd_labels_draw, RET_VOID, objects_writes_decline },
    { 0x00036FA0u, "journey_answer_first", sub_00036FA0, objects_glue_journey_answer_first, RET_VOID, objects_writes_decline },
    { 0x00037210u, "journey_keeper_delete", sub_00037210, objects_glue_journey_keeper_delete, RET_INT, objects_writes_decline },
    { 0x0004A4C0u, "damage_effect_delete", sub_0004A4C0, objects_glue_damage_effect_delete, RET_INT, objects_writes_decline },
    { 0x000415A0u, "object_delete", sub_000415A0, objects_glue_object_delete, RET_VOID, objects_writes_decline },
    { 0x0004A2B0u, "object_work_part_set", sub_0004A2B0, objects_glue_object_work_part_set, RET_VOID, objects_writes_decline },
    { 0x0004F4A0u, "character_play_clip", sub_0004F4A0, objects_glue_character_play_clip, RET_AL, objects_writes_decline },
    { 0x001083F0u, "helper_terms_total", sub_001083F0, objects_glue_helper_terms_total, RET_INT, objects_writes_none },
    { 0x00104780u, "held_object_set_8c", sub_00104780, objects_glue_held_object_set_8c, RET_VOID, objects_writes_held_object_set_8c },
    { 0x00104760u, "forward_to_held_object", sub_00104760, objects_glue_forward_to_held_object, RET_INT, objects_writes_forward_to_held_object },
    { 0x00019F90u, "prop_parts_step", sub_00019F90, objects_glue_prop_parts_step, RET_VOID, objects_writes_decline },
    { 0x00042680u, "skinned_thing_find_material", sub_00042680, objects_glue_skinned_thing_find_material, RET_VOID, objects_writes_skinned_thing_find_material },
    { 0x00015350u, "character_carried_make", sub_00015350, objects_glue_character_carried_make, RET_VOID, objects_writes_decline },
    { 0x00011860u, "character_animation_step", sub_00011860, objects_glue_character_animation_step, RET_VOID, objects_writes_decline },
    { 0x00013AB0u, "carrying_character_step", sub_00013AB0, objects_glue_carrying_character_step, RET_VOID, objects_writes_decline },
    { 0x00013B00u, "owned_things_erase", sub_00013B00, objects_glue_owned_things_erase, RET_INT, objects_writes_decline },
    { 0x000428F0u, "prop_looks_step", sub_000428F0, objects_glue_prop_looks_step, RET_VOID, objects_writes_prop_looks_step },
    { 0x0008D650u, "character_group_update", sub_0008D650, objects_glue_character_group_update, RET_VOID, objects_writes_decline },
    { 0x0008D780u, "character_group_message", sub_0008D780, objects_glue_character_group_message, RET_VOID, objects_writes_decline },
    { 0x00076130u, "polled_set_message", sub_00076130, objects_glue_polled_set_message, RET_VOID, objects_writes_decline },
    { 0x00076420u, "polled_set_construct", sub_00076420, objects_glue_polled_set_construct, RET_INT, objects_writes_decline },
    { 0x000738C0u, "player_held_of_kind", sub_000738C0, objects_glue_player_held_of_kind, RET_INT, objects_writes_none },
    { 0x000739E0u, "player_held_clear_0x108", sub_000739E0, objects_glue_player_held_clear_0x108, RET_INT, objects_writes_player_held_clear_0x108 },
    { 0x0007E7E0u, "object_by_id_of_kind", sub_0007E7E0, objects_glue_object_by_id_of_kind, RET_INT, objects_writes_none },
    { 0x0008E360u, "object_is_kind_ee6c29ec", sub_0008E360, objects_glue_object_is_kind_ee6c29ec, RET_INT, objects_writes_first_argument },
    { 0x0007DDE0u, "character_clip_start", sub_0007DDE0, objects_glue_character_clip_start, RET_AL, objects_writes_decline },
    { 0x0007E2B0u, "character_event_play", sub_0007E2B0, objects_glue_character_event_play, RET_INT, objects_writes_decline },
    { 0x0007E310u, "character_event_is_playing", sub_0007E310, objects_glue_character_event_is_playing, RET_INT, objects_writes_decline },
    { 0x0007E3F0u, "first_kept_effect_end", sub_0007E3F0, objects_glue_first_kept_effect_end, RET_VOID, objects_writes_decline },
    { 0x0007E410u, "second_kept_effect_start", sub_0007E410, objects_glue_second_kept_effect_start, RET_VOID, objects_writes_decline },
    { 0x0007E3D0u, "first_kept_effect_start", sub_0007E3D0, objects_glue_first_kept_effect_start, RET_VOID, objects_writes_decline },
    { 0x0007E430u, "second_kept_effect_end", sub_0007E430, objects_glue_second_kept_effect_end, RET_VOID, objects_writes_decline },
    { 0x0007E5D0u, "character_set_support", sub_0007E5D0, objects_glue_character_set_support, RET_VOID, objects_writes_decline },
    { 0x00080500u, "character_request_c530488b", sub_00080500, objects_glue_character_request_c530488b, RET_VOID, objects_writes_decline },
    { 0x000806F0u, "character_request_d3af99d1", sub_000806F0, objects_glue_character_request_d3af99d1, RET_VOID, objects_writes_decline },
    { 0x000817E0u, "character_state_ask", sub_000817E0, objects_glue_character_state_ask, RET_INT, objects_writes_decline },
    { 0x00081870u, "owned_body_set_velocity", sub_00081870, objects_glue_owned_body_set_velocity, RET_VOID, objects_writes_decline },
    { 0x000898E0u, "save_event_take", sub_000898E0, objects_glue_save_event_take, RET_INT, objects_writes_decline },
    { 0x00087D60u, "second_object_take_out", sub_00087D60, objects_glue_second_object_take_out, RET_VOID, objects_writes_decline },
    { 0x00087D00u, "first_object_take_out", sub_00087D00, objects_glue_first_object_take_out, RET_VOID, objects_writes_decline },
    { 0x00085410u, "character_switch_begin", sub_00085410, objects_glue_character_switch_begin, RET_VOID, objects_writes_decline },
    { 0x00084C30u, "first_character_played", sub_00084C30, objects_glue_first_character_played, RET_VOID, objects_writes_decline },
    { 0x00084BC0u, "second_character_played", sub_00084BC0, objects_glue_second_character_played, RET_VOID, objects_writes_decline },
    { 0x00081C40u, "character_in_two_states", sub_00081C40, objects_glue_character_in_two_states, RET_INT, objects_writes_none },
    { 0x00081970u, "nothing_at_work", sub_00081970, objects_glue_nothing_at_work, RET_INT, objects_writes_none },
    { 0x000816B0u, "character_start", sub_000816B0, objects_glue_character_start, RET_VOID, objects_writes_decline },
    { 0x0007F430u, "child_activate", sub_0007F430, objects_glue_child_activate, RET_VOID, objects_writes_decline },
    { 0x0007E6D0u, "character_place", sub_0007E6D0, objects_glue_character_place, RET_VOID, objects_writes_decline },
    { 0x0007E590u, "mover_part_ask_0x98", sub_0007E590, objects_glue_mover_part_ask_0x98, RET_INT, objects_writes_decline },
    { 0x0007E1D0u, "character_note_event", sub_0007E1D0, objects_glue_character_note_event, RET_VOID, objects_writes_decline },
    { 0x0007E190u, "character_hold_start", sub_0007E190, objects_glue_character_hold_start, RET_VOID, objects_writes_decline },
    { 0x0007DF20u, "tracks_set_part", sub_0007DF20, objects_glue_tracks_set_part, RET_VOID, objects_writes_tracks_set_part },
    { 0x0007B750u, "object_tell_286788", sub_0007B750, objects_glue_object_tell_286788, RET_VOID, objects_writes_decline },
    { 0x0007B220u, "name_set_save", sub_0007B220, objects_glue_name_set_save, RET_VOID, objects_writes_decline },
    { 0x0007B090u, "class_22c5d4_is_kind", sub_0007B090, objects_glue_class_22c5d4_is_kind, RET_INT, objects_writes_none },
    { 0x0007B060u, "character_within_limit", sub_0007B060, objects_glue_character_within_limit, RET_AL, objects_writes_none },
    { 0x0007A2B0u, "method_of_10d8e0", sub_0007A2B0, objects_glue_method_of_10d8e0, RET_INT, objects_writes_decline },
    { 0x00076190u, "world_drop_list", sub_00076190, objects_glue_world_drop_list, RET_VOID, objects_writes_decline },
    { 0x00081880u, "owned_body_set_orientation", sub_00081880, objects_glue_owned_body_set_orientation, RET_VOID, objects_writes_decline },
    { 0x000861A0u, "character_stop", sub_000861A0, objects_glue_character_stop, RET_VOID, objects_writes_decline },
    { 0x000861B0u, "character_resume", sub_000861B0, objects_glue_character_resume, RET_VOID, objects_writes_decline },
    { 0x0007EEB0u, "character_name_remove", sub_0007EEB0, objects_glue_character_name_remove, RET_VOID, objects_writes_character_name_remove },
    { 0x0007E0E0u, "character_aim_place", sub_0007E0E0, objects_glue_character_aim_place, RET_INT, objects_writes_decline },
    { 0x00082660u, "player_tune", sub_00082660, objects_glue_player_tune, RET_VOID, objects_writes_decline },
    { 0x0008A020u, "saves_step", sub_0008A020, objects_glue_saves_step, RET_INT, objects_writes_decline },
    { 0x00089F00u, "save_block_read", sub_00089F00, objects_glue_save_block_read, RET_VOID, objects_writes_decline },
    { 0x00089C80u, "save_slots_read", sub_00089C80, objects_glue_save_slots_read, RET_VOID, objects_writes_decline },
    { 0x00089B80u, "signed_block_read", sub_00089B80, objects_glue_signed_block_read, RET_AL, objects_writes_decline },
    { 0x0008DCD0u, "ship_flight_script_call", sub_0008DCD0, objects_glue_ship_flight_script_call, RET_INT, objects_writes_decline },
    { 0x00088A90u, "ship_delete", sub_00088A90, objects_glue_ship_delete, RET_INT, objects_writes_decline },
    { 0x0008C4C0u, "ship_base_delete", sub_0008C4C0, objects_glue_ship_base_delete, RET_INT, objects_writes_decline },
    { 0x00085280u, "player_leave_ship", sub_00085280, objects_glue_player_leave_ship, RET_AL, objects_writes_decline },
    { 0x00088340u, "ship_hang_second", sub_00088340, objects_glue_ship_hang_second, RET_VOID, objects_writes_decline },
    { 0x000882E0u, "ship_hang_first", sub_000882E0, objects_glue_ship_hang_first, RET_VOID, objects_writes_decline },
    { 0x00085FA0u, "carried_choice_hide", sub_00085FA0, objects_glue_carried_choice_hide, RET_VOID, objects_writes_decline },
    { 0x00080770u, "player_may_act_on", sub_00080770, objects_glue_player_may_act_on, RET_AL, objects_writes_decline },
    { 0x00080510u, "player_stagger", sub_00080510, objects_glue_player_stagger, RET_VOID, objects_writes_decline },
    { 0x00080F00u, "player_is_untouched", sub_00080F00, objects_glue_player_is_untouched, RET_AL, objects_writes_decline },
    { 0x0007F130u, "effect_shown_keep", sub_0007F130, objects_glue_effect_shown_keep, RET_VOID, objects_writes_decline },
    { 0x0007F040u, "third_kept_effect_end", sub_0007F040, objects_glue_third_kept_effect_end, RET_VOID, objects_writes_decline },
    { 0x0007EF90u, "sorted_names_add", sub_0007EF90, objects_glue_sorted_names_add, RET_VOID, objects_writes_sorted_names_add },
    { 0x0007F070u, "character_name_add", sub_0007F070, objects_glue_character_name_add, RET_VOID, objects_writes_character_name_add },
    { 0x0007DD30u, "character_stop_and_wait", sub_0007DD30, objects_glue_character_stop_and_wait, RET_VOID, objects_writes_decline },
    { 0x000885C0u, "spoken_line_say", sub_000885C0, objects_glue_spoken_line_say, RET_AL, objects_writes_decline },
    { 0x00089740u, "saves_start", sub_00089740, objects_glue_saves_start, RET_VOID, objects_writes_decline },
    { 0x000897E0u, "saves_block_read", sub_000897E0, objects_glue_saves_block_read, RET_VOID, objects_writes_decline },
    { 0x00089890u, "saves_slots_read", sub_00089890, objects_glue_saves_slots_read, RET_VOID, objects_writes_decline },
    { 0x00083870u, "owner_of_parts_destruct", sub_00083870, objects_glue_owner_of_parts_destruct, RET_VOID, objects_writes_decline },
    { 0x0008FCF0u, "model_state_message", sub_0008FCF0, objects_glue_model_state_message, RET_VOID, objects_writes_decline },
    { 0x0008EB70u, "first_state_message", sub_0008EB70, objects_glue_first_state_message, RET_VOID, objects_writes_decline },
    { 0x00056830u, "put_away_state_message", sub_00056830, objects_glue_put_away_state_message, RET_VOID, objects_writes_decline },
    { 0x00058780u, "other_body_set_mode", sub_00058780, objects_glue_other_body_set_mode, RET_VOID, objects_writes_decline },
    { 0x00058950u, "other_body_unused_message", sub_00058950, objects_glue_other_body_unused_message, RET_VOID, objects_writes_decline },
    { 0x00058F50u, "side_model_put_away", sub_00058F50, objects_glue_side_model_put_away, RET_VOID, objects_writes_decline },
    { 0x00058ED0u, "side_model_bring_out", sub_00058ED0, objects_glue_side_model_bring_out, RET_VOID, objects_writes_decline },
    { 0x000585E0u, "hanging_object_take_off", sub_000585E0, objects_glue_hanging_object_take_off, RET_VOID, objects_writes_decline },
    { 0x0004A3E0u, "class_2297c0_destroy", sub_0004A3E0, objects_glue_class_2297c0_destroy, RET_VOID, objects_writes_decline },
    { 0x0005DDE0u, "contact_tell_first", sub_0005DDE0, objects_glue_contact_tell_first, RET_VOID, objects_writes_decline },
    { 0x0005E3A0u, "contact_sort_out", sub_0005E3A0, objects_glue_contact_sort_out, RET_VOID, objects_writes_decline },
    { 0x0008D200u, "creature_message", sub_0008D200, objects_glue_creature_message, RET_VOID, objects_writes_decline },
    { 0x0002EBB0u, "frame_group_after_physics", sub_0002EBB0, objects_glue_frame_group_after_physics, RET_VOID, objects_writes_decline },
    { 0x0002EBE0u, "frame_group_step", sub_0002EBE0, objects_glue_frame_group_step, RET_VOID, objects_writes_decline },
    { 0x0002EC20u, "frame_group_update", sub_0002EC20, objects_glue_frame_group_update, RET_VOID, objects_writes_decline },
    { 0x000760C0u, "polled_objects_poll", sub_000760C0, objects_glue_polled_objects_poll, RET_VOID, objects_writes_decline },
    { 0x00043C20u, "view_change_note", sub_00043C20, objects_glue_view_change_note, RET_VOID, objects_writes_decline },
    { 0x001095A0u, "object_event_play", sub_001095A0, objects_glue_object_event_play, RET_AL, objects_writes_decline },
    { 0x00113CB0u, "started_effect_goes_on", sub_00113CB0, objects_glue_started_effect_goes_on, RET_AL, objects_writes_started_effect_goes_on },
    { 0x00011F90u, "character_effect_goes_on", sub_00011F90, objects_glue_character_effect_goes_on, RET_AL, objects_writes_character_effect_goes_on },
    { 0x00113E00u, "mode_name", sub_00113E00, objects_glue_mode_name, RET_INT, objects_writes_none },
    { 0x00111520u, "based_value_give", sub_00111520, objects_glue_based_value_give, RET_VOID, objects_writes_decline },
    { 0x00101730u, "ring_objects_tick", sub_00101730, objects_glue_ring_objects_tick, RET_VOID, objects_writes_decline },
    { 0x00104DB0u, "world_step", sub_00104DB0, objects_glue_world_step, RET_VOID, objects_writes_decline },
    { 0x00105170u, "world_empty", sub_00105170, objects_glue_world_empty, RET_VOID, objects_writes_decline },
    { 0x00105BD0u, "object_follower_drop", sub_00105BD0, objects_glue_object_follower_drop, RET_VOID, objects_writes_decline },
    { 0x00105C40u, "object_body_set_free", sub_00105C40, objects_glue_object_body_set_free, RET_AL, objects_writes_decline },
    { 0x00105FB0u, "object_set_engaged", sub_00105FB0, objects_glue_object_set_engaged, RET_AL, objects_writes_decline },
    { 0x00106AE0u, "object_made_remove", sub_00106AE0, objects_glue_object_made_remove, RET_VOID, objects_writes_decline },
    { 0x00106D40u, "object_other_records_post", sub_00106D40, objects_glue_object_other_records_post, RET_VOID, objects_writes_decline },
    { 0x00106DA0u, "object_records_post", sub_00106DA0, objects_glue_object_records_post, RET_VOID, objects_writes_decline },
    { 0x0010D690u, "body_follower_construct", sub_0010D690, objects_glue_body_follower_construct, RET_INT, objects_writes_body_follower_construct },
    { 0x0010D720u, "body_follower_step", sub_0010D720, objects_glue_body_follower_step, RET_VOID, objects_writes_decline },
    { 0x0010D870u, "body_follower_start", sub_0010D870, objects_glue_body_follower_start, RET_VOID, objects_writes_decline },
    { 0x0010D8E0u, "body_follower_stop", sub_0010D8E0, objects_glue_body_follower_stop, RET_VOID, objects_writes_decline },
    { 0x001061D0u, "object_follow_body", sub_001061D0, objects_glue_object_follow_body, RET_VOID, objects_writes_decline },
    { 0x001059B0u, "object_step_sounds", sub_001059B0, objects_glue_object_step_sounds, RET_VOID, objects_writes_decline },
    { 0x001066F0u, "object_step", sub_001066F0, objects_glue_object_step, RET_VOID, objects_writes_decline },
    { 0x00106E30u, "object_reach_update", sub_00106E30, objects_glue_object_reach_update, RET_VOID, objects_writes_decline },
    { 0x00107240u, "object_destroyed", sub_00107240, objects_glue_object_destroyed, RET_VOID, objects_writes_decline },
    { 0x001048E0u, "world_game_step", sub_001048E0, objects_glue_world_game_step, RET_VOID, objects_writes_decline },
    { 0x001048C0u, "game_world_delete", sub_001048C0, objects_glue_game_world_delete, RET_VOID, objects_writes_decline },
    { 0x00104960u, "world_draw_picture", sub_00104960, objects_glue_world_draw_picture, RET_VOID, objects_writes_decline },
    { 0x00105B50u, "character_body_clear", sub_00105B50, objects_glue_character_body_clear, RET_VOID, objects_writes_decline },
    { 0x00105BA0u, "character_mover_delete", sub_00105BA0, objects_glue_character_mover_delete, RET_VOID, objects_writes_decline },
    { 0x00104C20u, "put_off_messages_deliver", sub_00104C20, objects_glue_put_off_messages_deliver, RET_VOID, objects_writes_decline },
    { 0x00105280u, "world_step_begin", sub_00105280, objects_glue_world_step_begin, RET_VOID, objects_writes_decline },
    { 0x001053B0u, "handle_list_delete", sub_001053B0, objects_glue_handle_list_delete, RET_INT, objects_writes_decline },
    { 0x00105460u, "world_construct", sub_00105460, objects_glue_world_construct, RET_INT, objects_writes_decline },
    { 0x00106100u, "object_mode_set", sub_00106100, objects_glue_object_mode_set, RET_VOID, objects_writes_decline },
    { 0x0009B7E0u, "weapon_looks_step", sub_0009B7E0, objects_glue_weapon_looks_step, RET_VOID, objects_writes_decline },
    { 0x0009BDB0u, "weapon_effect_off", sub_0009BDB0, objects_glue_weapon_effect_off, RET_VOID, objects_writes_decline },
    { 0x0009B7C0u, "weapon_model_show", sub_0009B7C0, objects_glue_weapon_model_show, RET_VOID, objects_writes_decline },
    { 0x0009BD40u, "weapon_effect_on", sub_0009BD40, objects_glue_weapon_effect_on, RET_VOID, objects_writes_decline },
    { 0x0009BE20u, "weapon_looks_aim_point", sub_0009BE20, objects_glue_weapon_looks_aim_point, RET_VOID, objects_writes_decline },
    { 0x0009B6E0u, "weapon_looks_show", sub_0009B6E0, objects_glue_weapon_looks_show, RET_VOID, objects_writes_decline },
    { 0x0001E300u, "body_after_physics", sub_0001E300, objects_glue_body_after_physics, RET_VOID, objects_writes_decline },
    { 0x00111A80u, "probe_move", sub_00111A80, objects_glue_probe_move, RET_VOID, objects_writes_decline },
    { 0x001119D0u, "probe_put_in_world", sub_001119D0, objects_glue_probe_put_in_world, RET_VOID, objects_writes_decline },
    { 0x001119F0u, "probe_ask", sub_001119F0, objects_glue_probe_ask, RET_VOID, objects_writes_decline },
    { 0x001119B0u, "probe_destroy", sub_001119B0, objects_glue_probe_destroy, RET_VOID, objects_writes_decline },
    { 0x000A7790u, "ray_aim", sub_000A7790, objects_glue_ray_aim, RET_VOID, objects_writes_decline },
    { 0x00081B70u, "placement_turn", sub_00081B70, objects_glue_placement_turn, RET_VOID, objects_writes_decline },
    { 0x0011D770u, "clipped_object_step", sub_0011D770, objects_glue_clipped_object_step, RET_VOID, objects_writes_decline },
    { 0x00104710u, "handle_change_flags", sub_00104710, objects_glue_handle_change_flags, RET_VOID, objects_writes_decline },
    { 0x00104730u, "handle_set_colour", sub_00104730, objects_glue_handle_set_colour, RET_VOID, objects_writes_decline },
    { 0x000FA1B0u, "named_child_of", sub_000FA1B0, objects_glue_named_child_of, RET_INT, objects_writes_decline },
    { 0x0004A320u, "held_object_call", sub_0004A320, objects_glue_held_object_call, RET_VOID, objects_writes_decline },
    { 0x00104720u, "handle_move_object", sub_00104720, objects_glue_handle_move_object, RET_VOID, objects_writes_decline },
    { 0x001047D0u, "handle_call_11be20", sub_001047D0, objects_glue_handle_call_11be20, RET_VOID, objects_writes_decline },
    { 0x0010C0F0u, "attached_items_call", sub_0010C0F0, objects_glue_attached_items_call, RET_VOID, objects_writes_decline },
    { 0x0003AEF0u, "character_effect_follow", sub_0003AEF0, objects_glue_character_effect_follow, RET_VOID, objects_writes_decline },
    { 0x000DB0E0u, "kept_routine_call", sub_000DB0E0, objects_glue_kept_routine_call, RET_VOID, objects_writes_decline },
    { 0x000D2E50u, "as_resource_manager", sub_000D2E50, objects_glue_as_resource_manager, RET_INT, objects_writes_none },
    { 0x000D2480u, "voice_forget", sub_000D2480, objects_glue_voice_forget, RET_VOID, objects_writes_decline },
    { 0x000D2410u, "sound_object_finish", sub_000D2410, objects_glue_sound_object_finish, RET_VOID, objects_writes_decline },
    { 0x000D09F0u, "sounds_reset", sub_000D09F0, objects_glue_sounds_reset, RET_VOID, objects_writes_decline },
    { 0x000CFE20u, "slot_object_finish", sub_000CFE20, objects_glue_slot_object_finish, RET_VOID, objects_writes_decline },
    { 0x000DB450u, "manager_step", sub_000DB450, objects_glue_manager_step, RET_VOID, objects_writes_decline },
    { 0x000DB0F0u, "level_load_begin", sub_000DB0F0, objects_glue_level_load_begin, RET_AL, objects_writes_decline },
    { 0x000DB540u, "startup_path_make", sub_000DB540, objects_glue_startup_path_make, RET_INT, objects_writes_startup_path_make },
    { 0x000D39F0u, "sound_end_script_set", sub_000D39F0, objects_glue_sound_end_script_set, RET_VOID, objects_writes_decline },
    { 0x000D3A40u, "sound_end_script_run", sub_000D3A40, objects_glue_sound_end_script_run, RET_VOID, objects_writes_decline },
    { 0x000DB980u, "database_step_function_set", sub_000DB980, objects_glue_database_step_function_set, RET_VOID, objects_writes_decline },
    { 0x000DB9F0u, "database_other_function_set", sub_000DB9F0, objects_glue_database_other_function_set, RET_VOID, objects_writes_decline },
    { 0x000DB9C0u, "database_script_step", sub_000DB9C0, objects_glue_database_script_step, RET_VOID, objects_writes_decline },
    { 0x000DB220u, "database_find_by_name", sub_000DB220, objects_glue_database_find_by_name, RET_INT, objects_writes_decline },
    { 0x000DAA50u, "lua_file_open", sub_000DAA50, objects_glue_lua_file_open, RET_INT, objects_writes_decline },
    { 0x000DAA70u, "lua_file_close", sub_000DAA70, objects_glue_lua_file_close, RET_INT, objects_writes_lua_file_close },
    { 0x00108260u, "prop_body_make", sub_00108260, objects_glue_prop_body_make, RET_INT, objects_writes_decline },
    { 0x00119940u, "body_keeper_make_bodies", sub_00119940, objects_glue_body_keeper_make_bodies, RET_VOID, objects_writes_decline },
    { 0x001066B0u, "prop_late_step", sub_001066B0, objects_glue_prop_late_step, RET_VOID, objects_writes_decline },
    { 0x001064E0u, "prop_spots_place", sub_001064E0, objects_glue_prop_spots_place, RET_VOID, objects_writes_prop_spots_place },
    { 0x001065C0u, "prop_spots_step", sub_001065C0, objects_glue_prop_spots_step, RET_VOID, objects_writes_decline },
    { 0x00106C30u, "prop_spots_make", sub_00106C30, objects_glue_prop_spots_make, RET_INT, objects_writes_decline },
    { 0x00107F10u, "instance_look_any", sub_00107F10, objects_glue_instance_look_any, RET_VOID, objects_writes_decline },
    { 0x0008C240u, "object_do_b4_while_alive", sub_0008C240, objects_glue_object_do_b4_while_alive, RET_VOID, objects_writes_decline },
    { 0x0008C1E0u, "object_effect_with_controller", sub_0008C1E0, objects_glue_object_effect_with_controller, RET_VOID, objects_writes_decline },
    { 0x0003A3C0u, "behaviours_begin", sub_0003A3C0, objects_glue_behaviours_begin, RET_VOID, objects_writes_decline },
    { 0x000520C0u, "group_message", sub_000520C0, objects_glue_group_message, RET_VOID, objects_writes_decline },
    { 0x00065E50u, "simulate_65e00", sub_00065E50, objects_glue_simulate_65e00, RET_VOID, objects_writes_decline },
    { 0x00065F60u, "simulate_65eb0", sub_00065F60, objects_glue_simulate_65eb0, RET_VOID, objects_writes_decline },
    { 0x00066D70u, "simulate_66be0", sub_00066D70, objects_glue_simulate_66be0, RET_VOID, objects_writes_decline },
    { 0x00068FC0u, "simulate_68ee0", sub_00068FC0, objects_glue_simulate_68ee0, RET_VOID, objects_writes_decline },
    { 0x00092140u, "simulate_920d0", sub_00092140, objects_glue_simulate_920d0, RET_VOID, objects_writes_decline },
    { 0x000DAA30u, "owned_item_tell_owner", sub_000DAA30, objects_glue_owned_item_tell_owner, RET_VOID, objects_writes_decline },
    { 0x000D9480u, "message_list_tell", sub_000D9480, objects_glue_message_list_tell, RET_VOID, objects_writes_decline },
    { 0x00012A60u, "character_after_physics", sub_00012A60, objects_glue_character_after_physics, RET_VOID, objects_writes_decline },
    { 0x00011290u, "character_renumber", sub_00011290, objects_glue_character_renumber, RET_VOID, objects_writes_decline },
    { 0x000113D0u, "character_let_go", sub_000113D0, objects_glue_character_let_go, RET_INT, objects_writes_decline },
    { 0x000139B0u, "character_after_physics_4", sub_000139B0, objects_glue_character_after_physics_4, RET_VOID, objects_writes_decline },
    { 0x00012240u, "body_owner_test", sub_00012240, objects_glue_body_owner_test, RET_AL, objects_writes_none },
    { 0x000121B0u, "body_owner_set_in_world", sub_000121B0, objects_glue_body_owner_set_in_world, RET_INT, objects_writes_decline },
    { 0x00012230u, "body_owner_is_idle", sub_00012230, objects_glue_body_owner_is_idle, RET_AL, objects_writes_decline },
    { 0x00012100u, "body_owner_drive", sub_00012100, objects_glue_body_owner_drive, RET_VOID, objects_writes_decline },
    { 0x00012110u, "body_owner_drive_spin", sub_00012110, objects_glue_body_owner_drive_spin, RET_VOID, objects_writes_decline },
    { 0x00012140u, "body_owner_set_spin", sub_00012140, objects_glue_body_owner_set_spin, RET_VOID, objects_writes_decline },
    { 0x00012150u, "body_owner_spin", sub_00012150, objects_glue_body_owner_spin, RET_VOID, objects_writes_decline },
    { 0x00012160u, "body_owner_push", sub_00012160, objects_glue_body_owner_push, RET_VOID, objects_writes_decline },
    { 0x00012170u, "body_owner_position", sub_00012170, objects_glue_body_owner_position, RET_VOID, objects_writes_decline },
    { 0x00012180u, "body_owner_orientation", sub_00012180, objects_glue_body_owner_orientation, RET_VOID, objects_writes_decline },
    { 0x00012190u, "body_owner_place", sub_00012190, objects_glue_body_owner_place, RET_VOID, objects_writes_decline },
    { 0x000121A0u, "body_owner_turn", sub_000121A0, objects_glue_body_owner_turn, RET_VOID, objects_writes_decline },
    { 0x000121D0u, "body_owner_pass_on_34", sub_000121D0, objects_glue_body_owner_pass_on_34, RET_VOID, objects_writes_decline },
    { 0x000121E0u, "body_owner_set_value_9c", sub_000121E0, objects_glue_body_owner_set_value_9c, RET_VOID, objects_writes_decline },
    { 0x000121F0u, "body_owner_set_value_a0", sub_000121F0, objects_glue_body_owner_set_value_a0, RET_VOID, objects_writes_decline },
    { 0x00012200u, "body_owner_set_motion_14", sub_00012200, objects_glue_body_owner_set_motion_14, RET_VOID, objects_writes_decline },
    { 0x00012210u, "body_owner_set_motion_18", sub_00012210, objects_glue_body_owner_set_motion_18, RET_VOID, objects_writes_decline },
    { 0x00012220u, "body_owner_set_free", sub_00012220, objects_glue_body_owner_set_free, RET_VOID, objects_writes_decline },
    { 0x00012250u, "body_owner_is_attached", sub_00012250, objects_glue_body_owner_is_attached, RET_AL, objects_writes_decline },
    { 0x00012260u, "body_owner_before_step", sub_00012260, objects_glue_body_owner_before_step, RET_VOID, objects_writes_decline },
    { 0x00012270u, "body_owner_after_step", sub_00012270, objects_glue_body_owner_after_step, RET_VOID, objects_writes_decline },
    { 0x00011380u, "character_steps_normally", sub_00011380, objects_glue_character_steps_normally, RET_AL, objects_writes_none },
    { 0x00016EA0u, "character_body_is_of_four", sub_00016EA0, objects_glue_character_body_is_of_four, RET_AL, objects_writes_none },
    { 0x00016E80u, "character_body_is_singled_out", sub_00016E80, objects_glue_character_body_is_singled_out, RET_AL, objects_writes_none },
    { 0x00017480u, "actor_description_value", sub_00017480, objects_glue_actor_description_value, RET_ST0, objects_writes_none },
    { 0x0001AF80u, "behaviour_actor_description", sub_0001AF80, objects_glue_behaviour_actor_description, RET_INT, objects_writes_none },
    { 0x000266F0u, "behaviour_end_and_resume", sub_000266F0, objects_glue_behaviour_end_and_resume, RET_VOID, objects_writes_decline },
    { 0x0002F8C0u, "characters_late_step", sub_0002F8C0, objects_glue_characters_late_step, RET_VOID, objects_writes_decline },
    { 0x0003BBD0u, "vehicle_wheels_step", sub_0003BBD0, objects_glue_vehicle_wheels_step, RET_VOID, objects_writes_decline },
    { 0x0001BFE0u, "timed_behaviour_step", sub_0001BFE0, objects_glue_timed_behaviour_step, RET_VOID, objects_writes_timed_behaviour_step },
    { 0x0001AF90u, "behaviour_abilities_update", sub_0001AF90, objects_glue_behaviour_abilities_update, RET_VOID, objects_writes_decline },
    { 0x0001B300u, "behaviour_event", sub_0001B300, objects_glue_behaviour_event, RET_VOID, objects_writes_decline },
    { 0x000417C0u, "script_value_read", sub_000417C0, objects_glue_script_value_read, RET_INT, objects_writes_none },
    { 0x0001B0E0u, "behaviour_take_switches", sub_0001B0E0, objects_glue_behaviour_take_switches, RET_VOID, objects_writes_behaviour_take_switches },
    { 0x0001C030u, "wander_parts_hear", sub_0001C030, objects_glue_wander_parts_hear, RET_AL, objects_writes_decline },
    { 0x0001F330u, "state_keeper_first_states", sub_0001F330, objects_glue_state_keeper_first_states, RET_VOID, objects_writes_state_keeper_first_states },
    { 0x0001F010u, "state_keeper_twelve_states", sub_0001F010, objects_glue_state_keeper_twelve_states, RET_VOID, objects_writes_decline },
    { 0x0003A340u, "numbered_parts_event", sub_0003A340, objects_glue_numbered_parts_event, RET_VOID, objects_writes_decline },
    { 0x0003A3E0u, "numbered_parts_choose", sub_0003A3E0, objects_glue_numbered_parts_choose, RET_VOID, objects_writes_decline },
    { 0x0003A3A0u, "numbered_parts_start", sub_0003A3A0, objects_glue_numbered_parts_start, RET_VOID, objects_writes_decline },
    { 0x0003A760u, "task_run", sub_0003A760, objects_glue_task_run, RET_VOID, objects_writes_decline },
    { 0x000817C0u, "field_130_48", sub_000817C0, objects_glue_field_130_48, RET_INT, objects_writes_none },
    { 0x00082550u, "fields_30_34_equal", sub_00082550, objects_glue_fields_30_34_equal, RET_INT, objects_writes_none },
    { 0x000CE640u, "find_in_table_2c04", sub_000CE640, objects_glue_find_in_table_2c04, RET_INT, objects_writes_none },
    { 0x00035020u, "set_74_78", sub_00035020, objects_glue_set_74_78, RET_INT, objects_writes_74_78 },
    { 0x000CFCE0u, "flags_46_update", sub_000CFCE0, objects_glue_flags_46_update, RET_INT, objects_writes_flags_46 },
    { 0x000D2200u, "slot_take_or_release", sub_000D2200, objects_glue_slot_take_or_release, RET_INT, objects_writes_slot_take_or_release },
    { 0x000CFD00u, "set_kind3_vector", sub_000CFD00, objects_glue_set_kind3_vector, RET_INT, objects_writes_kind3_vector },
    { 0x000D0190u, "positioned_handle_set", sub_000D0190, objects_glue_positioned_handle_set, RET_INT, objects_writes_positioned_handle_set },
    { 0x000D01D0u, "three_part_sound_start", sub_000D01D0, objects_glue_three_part_sound_start, RET_AL, objects_writes_three_part_sound_start },
    { 0x000E27D0u, "mark_up_tree", sub_000E27D0, objects_glue_mark_up_tree, RET_INT, objects_writes_mark_up_tree },
    { 0x0011F020u, "object_nodes_update", sub_0011F020, objects_glue_object_nodes_update, RET_VOID, objects_writes_decline },
    { 0x0011D060u, "effect_parts_update", sub_0011D060, objects_glue_effect_parts_update, RET_VOID, objects_writes_decline },
    { 0x0011CF30u, "effect_step", sub_0011CF30, objects_glue_effect_step, RET_INT, objects_writes_decline },
    { 0x0011D350u, "effect_make", sub_0011D350, objects_glue_effect_make, RET_VOID, objects_writes_decline },
    { 0x0011D0C0u, "effect_parts_set_flags", sub_0011D0C0, objects_glue_effect_parts_set_flags, RET_VOID, objects_writes_decline },
    { 0x00067040u, "nearest_keep", sub_00067040, objects_glue_nearest_keep, RET_VOID, objects_writes_decline },
    { 0x00035170u, "carried_step", sub_00035170, objects_glue_carried_step, RET_VOID, objects_writes_decline },
    { 0x0011CEA0u, "effect_parts_hand", sub_0011CEA0, objects_glue_effect_parts_hand, RET_VOID, objects_writes_decline },
    { 0x000CFB50u, "construct_232a14", sub_000CFB50, objects_glue_construct_232a14, RET_INT, objects_writes_ecx_8 },
    { 0x0003A510u, "set_vtable_228a60", sub_0003A510, objects_glue_set_vtable_228a60, RET_VOID, objects_writes_ecx_4 },
    { 0x000B8320u, "construct_230f20", sub_000B8320, objects_glue_construct_230f20, RET_INT, objects_writes_ecx_16 },
    { 0x000B8380u, "sphere_shape_construct", sub_000B8380, objects_glue_sphere_shape_construct, RET_INT, objects_writes_ecx_16 },
    { 0x000B8000u, "capsule_shape_construct", sub_000B8000, objects_glue_capsule_shape_construct, RET_INT, objects_writes_capsule_shape },
    { 0x000C7E80u, "nothing_1arg", sub_000C7E80, objects_glue_nothing_1arg, RET_VOID, objects_writes_none },
    { 0x00055CF0u, "message_55cf0", sub_00055CF0, objects_glue_message_55cf0, RET_INT, objects_writes_message_55cf0 },
    { 0x00013F60u, "angle_difference", sub_00013F60, vecmath_glue_angle_difference, RET_ST0, vecmath_writes_none },
    { 0x000D41B0u, "float_fmod", sub_000D41B0, vecmath_glue_fmod, RET_ST0, vecmath_writes_none },
    { 0x000FA050u, "positive_angle_remainder", sub_000FA050, vecmath_glue_positive_angle_remainder, RET_VOID, vecmath_writes_positive_angle_remainder },
    { 0x000D4200u, "float_pow", sub_000D4200, vecmath_glue_pow, RET_ST0, vecmath_writes_none },
    { 0x00168600u, "lanes_above_threshold", sub_00168600, vecmath_glue_lanes_above_threshold, RET_INT, vecmath_writes_arg2_word },
    { 0x00168640u, "vec4_inverse_sqrt_lanes", sub_00168640, vecmath_glue_vec4_inverse_sqrt_lanes, RET_INT, vecmath_writes_arg0_vec4 },
    { 0x000D4960u, "vec4_multiply_lanes", sub_000D4960, vecmath_glue_vec4_multiply_lanes, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x00050EA0u, "heading_set", sub_00050EA0, vecmath_glue_heading_set, RET_INT, vecmath_writes_heading_set },
    { 0x00050800u, "heading_store", sub_00050800, vecmath_glue_heading_store, RET_VOID, vecmath_writes_heading_store },
    { 0x000D5A00u, "quat_multiply", sub_000D5A00, vecmath_glue_quat_multiply, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x001917E0u, "list_node_init", sub_001917E0, containers_glue_list_node_init, RET_INT, containers_writes_list_node_init },
    { 0x0009E310u, "list_add_unique", sub_0009E310, containers_glue_list_add_unique, RET_INT, containers_writes_list_add },
    { 0x00104E90u, "world_doom_object", sub_00104E90, lists_glue_world_doom_object, RET_VOID, lists_writes_decline },
    { 0x0002FB70u, "list_remove", sub_0002FB70, containers_glue_list_remove, RET_INT, containers_writes_list_remove },
    { 0x00065F80u, "listed_object_delete", sub_00065F80, containers_glue_listed_object_delete, RET_INT, containers_writes_listed_object_delete },
    { 0x00065FC0u, "class_22ae2c_init", sub_00065FC0, memory_glue_class_22ae2c_init, RET_INT, memory_writes_class_22ae2c_init },
    { 0x000836E0u, "pair_array_find", sub_000836E0, containers_glue_pair_array_find, RET_INT, containers_writes_pair_array },
    { 0x00111BD0u, "dword_array_erase_a", sub_00111BD0, containers_glue_erase_111bd0, RET_INT, containers_writes_erase_111bd0 },
    { 0x00110AC0u, "owning_node_list_erase", sub_00110AC0, containers_glue_owning_node_list_erase, RET_VOID, small_writes_decline },
    { 0x00112B90u, "owning_intrusive_list_erase", sub_00112B90, containers_glue_owning_intrusive_list_erase, RET_VOID, small_writes_decline },
    { 0x00110C70u, "owning_short_array_erase", sub_00110C70, containers_glue_owning_short_array_erase, RET_VOID, small_writes_decline },
    { 0x0011B640u, "owning_array_erase", sub_0011B640, containers_glue_owning_array_erase, RET_VOID, small_writes_decline },
    { 0x00111230u, "owning_holder_construct", sub_00111230, containers_glue_owning_holder_construct, RET_INT, small_writes_decline },
    { 0x001112C0u, "owning_holder_destroy", sub_001112C0, containers_glue_owning_holder_destroy, RET_VOID, small_writes_decline },
    { 0x00011C50u, "dword_array_erase_b", sub_00011C50, containers_glue_erase_11c50, RET_INT, containers_writes_erase_11c50 },
    { 0x0001A1F0u, "owned_objects_erase", sub_0001A1F0, containers_glue_owned_objects_erase, RET_VOID, objects_writes_decline },
    { 0x0001A320u, "character_owned_objects_clear", sub_0001A320, containers_glue_character_owned_objects_clear, RET_VOID, objects_writes_decline },
    { 0x000357C0u, "record40_vector_erase", sub_000357C0, containers_glue_record40_vector_erase, RET_INT, containers_writes_record40_vector_erase },
    { 0x000D69B0u, "mat4_inverse_rigid", sub_000D69B0, matrix_glue_inverse_rigid, RET_INT, matrix_writes_mat4 },
    { 0x000B87B0u, "vec4_normalize_fast", sub_000B87B0, matrix_glue_vec4_normalize_fast, RET_VOID, matrix_writes_vec4 },
    { 0x000B8990u, "quat_slerp", sub_000B8990, matrix_glue_quat_slerp, RET_VOID, matrix_writes_vec4 },
    { 0x000909C0u, "slot_table_release", sub_000909C0, containers_glue_slot_table_release, RET_INT, containers_writes_slot_table },
    { 0x000306D0u, "lua_references_drop_all", sub_000306D0, containers_glue_lua_references_drop_all, RET_VOID, containers_writes_lua_references_drop_all },
    { 0x00030910u, "lua_reference_set_destroy", sub_00030910, containers_glue_lua_reference_set_destroy, RET_VOID, containers_writes_lua_reference_set_destroy },
    { 0x00030390u, "event_tell", sub_00030390, containers_glue_event_tell, RET_VOID, objects_writes_decline },
    { 0x00030400u, "event_keep_function", sub_00030400, containers_glue_event_keep_function, RET_VOID, objects_writes_decline },
    { 0x00030450u, "event_tell_number", sub_00030450, containers_glue_event_tell_number, RET_VOID, objects_writes_decline },
    { 0x000304D0u, "event_tell_string", sub_000304D0, containers_glue_event_tell_string, RET_VOID, objects_writes_decline },
    { 0x00031330u, "traffic_functions_register", sub_00031330, containers_glue_traffic_functions_register, RET_VOID, objects_writes_decline },
    { 0x00049B60u, "building_functions_register", sub_00049B60, containers_glue_building_functions_register, RET_VOID, objects_writes_decline },
    { 0x00052940u, "player_functions_register", sub_00052940, containers_glue_player_functions_register, RET_VOID, objects_writes_decline },
    { 0x000662B0u, "object_pair_table_destroy", sub_000662B0, containers_glue_object_pair_table_destroy, RET_VOID, objects_writes_decline },
    { 0x00081280u, "thing_note", sub_00081280, containers_glue_thing_note, RET_VOID, objects_writes_decline },
    { 0x0007E810u, "sorted_numbers_place", sub_0007E810, containers_glue_sorted_numbers_place, RET_INT, containers_writes_sorted_numbers_place },
    { 0x00065540u, "sweep_offer_ring", sub_00065540, containers_glue_sweep_offer_ring, RET_VOID, objects_writes_decline },
    { 0x00065470u, "sweep_offer_array", sub_00065470, containers_glue_sweep_offer_array, RET_VOID, objects_writes_decline },
    { 0x00064840u, "named_thing_set_flags", sub_00064840, containers_glue_named_thing_set_flags, RET_AL, objects_writes_decline },
    { 0x00063AF0u, "slot_table_value_of", sub_00063AF0, containers_glue_slot_table_value_of, RET_INT, small_writes_none },
    { 0x00069EA0u, "script_functions_forget", sub_00069EA0, containers_glue_script_functions_forget, RET_VOID, objects_writes_decline },
    { 0x000FD110u, "keyed_table_construct", sub_000FD110, containers_glue_keyed_table_construct, RET_INT, containers_writes_keyed_table_construct },
    { 0x000FC870u, "keyed_table_destroy", sub_000FC870, containers_glue_keyed_table_destroy, RET_VOID, containers_writes_keyed_table_destroy },
    { 0x000FD190u, "keyed_table_free_values", sub_000FD190, containers_glue_keyed_table_free_values, RET_VOID, containers_writes_keyed_table_free_values },
    { 0x000FC8B0u, "keyed_table_free_named_values", sub_000FC8B0, containers_glue_keyed_table_free_named_values, RET_VOID, containers_writes_keyed_table_free_named_values },
    { 0x0006A0D0u, "script_functions_destroy", sub_0006A0D0, containers_glue_script_functions_destroy, RET_VOID, objects_writes_decline },
    { 0x00116030u, "record_tables_close", sub_00116030, containers_glue_record_tables_close, RET_VOID, objects_writes_decline },
    { 0x00112C40u, "cin_library_destroy", sub_00112C40, containers_glue_cin_library_destroy, RET_VOID, objects_writes_decline },
    { 0x0011B900u, "effect_group_destroy", sub_0011B900, containers_glue_effect_group_destroy, RET_VOID, objects_writes_decline },
    { 0x000D8660u, "slot_pool_release", sub_000D8660, containers_glue_slot_pool_release, RET_INT, containers_writes_slot_pool_release },
    { 0x000D87A0u, "slot_pool_take", sub_000D87A0, containers_glue_slot_pool_take, RET_INT, containers_writes_slot_pool_take },
    { 0x000D8700u, "slot_pool_grow", sub_000D8700, containers_glue_slot_pool_grow, RET_VOID, containers_writes_slot_pool_grow },
    { 0x000D86A0u, "pool_blocks_free", sub_000D86A0, containers_glue_pool_blocks_free, RET_VOID, containers_writes_pool_blocks_free },
    { 0x000D8920u, "slot_pool_destroy", sub_000D8920, containers_glue_slot_pool_destroy, RET_VOID, containers_writes_decline_slot_pool_life },
    { 0x00104880u, "game_slot_pool_make", sub_00104880, containers_glue_game_slot_pool_make, RET_VOID, containers_writes_decline_slot_pool_life },
    { 0x00104980u, "game_slot_pool_delete", sub_00104980, containers_glue_game_slot_pool_delete, RET_VOID, containers_writes_decline_slot_pool_life },
    { 0x000D88A0u, "slot_pool_construct", sub_000D88A0, containers_glue_slot_pool_construct, RET_INT, containers_writes_decline_slot_pool_life },
    { 0x000D8850u, "slot_pool_acquire", sub_000D8850, containers_glue_slot_pool_acquire, RET_INT, containers_writes_slot_pool_acquire },
    { 0x00111590u, "slot_object_destroy", sub_00111590, containers_glue_slot_object_destroy, RET_INT, containers_writes_slot_object_destroy },
    { 0x00104EE0u, "listed_slot_object_destroy", sub_00104EE0, containers_glue_listed_slot_object_destroy, RET_VOID, containers_writes_listed_slot_object_destroy },
    { 0x00111620u, "slot_object_construct", sub_00111620, containers_glue_slot_object_construct, RET_INT, containers_writes_slot_object_construct },
    { 0x0005A780u, "timed_table_construct", sub_0005A780, containers_glue_timed_table_construct, RET_INT, containers_writes_timed_table_construct },
    { 0x0011A230u, "construct_236910", sub_0011A230, containers_glue_construct_236910, RET_INT, containers_writes_construct_236910 },
    { 0x00114AD0u, "construct_2363d0", sub_00114AD0, containers_glue_construct_2363d0, RET_INT, containers_writes_construct_2363d0 },
    { 0x00070DB0u, "construct_object_248a10", sub_00070DB0, containers_glue_construct_object_248a10, RET_INT, containers_writes_construct_object_248a10 },
    { 0x00070DD0u, "destroy_object_248a10", sub_00070DD0, containers_glue_destroy_object_248a10, RET_VOID, objects_writes_decline },
    { 0x0006C500u, "construct_22b658", sub_0006C500, containers_glue_construct_22b658, RET_INT, containers_writes_construct_22b658 },
    { 0x00052ED0u, "record_70_field_4", sub_00052ED0, objects_glue_record_70_field_4, RET_INT, objects_writes_none },
    { 0x00080740u, "linked_flag_2c", sub_00080740, objects_glue_linked_flag_2c, RET_INT, objects_writes_none },
    { 0x00139490u, "lua_is_nil", sub_00139490, objects_glue_lua_is_nil, RET_INT, objects_writes_none },
    { 0x001394B0u, "lua_is_none", sub_001394B0, objects_glue_lua_is_none, RET_INT, objects_writes_none },
    { 0x00070D50u, "lua_switch_argument", sub_00070D50, objects_glue_lua_switch_argument, RET_AL, objects_writes_none },
    { 0x0007A810u, "acting_part_end", sub_0007A810, objects_glue_acting_part_end, RET_VOID, objects_writes_decline },
    { 0x0007B0C0u, "acting_part_construct", sub_0007B0C0, objects_glue_acting_part_construct, RET_INT, objects_writes_decline },
    { 0x00073F10u, "player_start_construct", sub_00073F10, objects_glue_player_start_construct, RET_INT, objects_writes_decline },
    { 0x0006F2B0u, "objective_of_another_construct", sub_0006F2B0, objects_glue_objective_of_another_construct, RET_INT, objects_writes_decline },
    { 0x0006E0E0u, "objective_of_number_construct", sub_0006E0E0, objects_glue_objective_of_number_construct, RET_INT, objects_writes_decline },
    { 0x0006E070u, "objective_22b8ec_construct", sub_0006E070, objects_glue_objective_22b8ec_construct, RET_INT, objects_writes_decline },
    { 0x0006DF50u, "objective_stop", sub_0006DF50, objects_glue_objective_stop, RET_VOID, objects_writes_decline },
    { 0x0006DF10u, "objective_start", sub_0006DF10, objects_glue_objective_start, RET_VOID, objects_writes_decline },
    { 0x0006DEA0u, "objective_call_for", sub_0006DEA0, objects_glue_objective_call_for, RET_VOID, objects_writes_decline },
    { 0x0006C8F0u, "script_add_missions", sub_0006C8F0, objects_glue_script_add_missions, RET_VOID, objects_writes_decline },
    { 0x0006C6A0u, "player_tags_update", sub_0006C6A0, objects_glue_player_tags_update, RET_VOID, objects_writes_decline },
    { 0x0006C290u, "script_mission_register_type", sub_0006C290, objects_glue_script_mission_register_type, RET_INT, objects_writes_decline },
    { 0x0006C180u, "script_mission_call", sub_0006C180, objects_glue_script_mission_call, RET_INT, objects_writes_decline },
    { 0x0006BD50u, "script_mission_active", sub_0006BD50, objects_glue_script_mission_active, RET_INT, objects_writes_decline },
    { 0x00030AB0u, "script_actors_call", sub_00030AB0, objects_glue_script_actors_call, RET_INT, objects_writes_decline },
    { 0x000496B0u, "script_buildings_call", sub_000496B0, objects_glue_script_buildings_call, RET_INT, objects_writes_decline },
    { 0x00074130u, "state_handler_and_script", sub_00074130, objects_glue_state_handler_and_script, RET_VOID, objects_writes_decline },
    { 0x00073FB0u, "script_table_string", sub_00073FB0, objects_glue_script_table_string, RET_INT, objects_writes_decline },
    { 0x000814E0u, "script_string_or", sub_000814E0, objects_glue_script_string_or, RET_INT, objects_writes_decline },
    { 0x000814B0u, "script_integer_or", sub_000814B0, objects_glue_script_integer_or, RET_INT, objects_writes_script_integer_or },
    { 0x00089020u, "powerup_set_script_function", sub_00089020, objects_glue_powerup_set_script_function, RET_VOID, objects_writes_decline },
    { 0x00082620u, "player_tell_script_bar", sub_00082620, objects_glue_player_tell_script_bar, RET_VOID, objects_writes_decline },
    { 0x000825A0u, "player_tell_script_hit", sub_000825A0, objects_glue_player_tell_script_hit, RET_VOID, objects_writes_decline },
    { 0x00081010u, "script_player_class", sub_00081010, objects_glue_script_player_class, RET_INT, objects_writes_decline },
    { 0x00073990u, "script_last_type_thought", sub_00073990, objects_glue_script_last_type_thought, RET_INT, objects_writes_decline },
    { 0x00072530u, "script_call_tag_effect", sub_00072530, objects_glue_script_call_tag_effect, RET_INT, objects_writes_decline },
    { 0x000713D0u, "script_is_id_in_group", sub_000713D0, objects_glue_script_is_id_in_group, RET_INT, objects_writes_decline },
    { 0x00071050u, "script_region_position", sub_00071050, objects_glue_script_region_position, RET_INT, objects_writes_decline },
    { 0x0008BDB0u, "script_save_slots_used", sub_0008BDB0, objects_glue_script_save_slots_used, RET_INT, objects_writes_decline },
    { 0x0008BCF0u, "script_save_slot_state", sub_0008BCF0, objects_glue_script_save_slot_state, RET_INT, objects_writes_decline },
    { 0x0008BDF0u, "script_saved_text_find", sub_0008BDF0, objects_glue_script_saved_text_find, RET_INT, objects_writes_decline },
    { 0x0008BA90u, "script_saved_number_find", sub_0008BA90, objects_glue_script_saved_number_find, RET_INT, objects_writes_decline },
    { 0x0008B9A0u, "script_saved_key_find", sub_0008B9A0, objects_glue_script_saved_key_find, RET_INT, objects_writes_decline },
    { 0x0008BBE0u, "script_saved_text_remove", sub_0008BBE0, objects_glue_script_saved_text_remove, RET_INT, objects_writes_decline },
    { 0x0008B980u, "script_saved_key_remove", sub_0008B980, objects_glue_script_saved_key_remove, RET_INT, objects_writes_decline },
    { 0x0008BE90u, "script_saved_text_add", sub_0008BE90, objects_glue_script_saved_text_add, RET_INT, objects_writes_decline },
    { 0x0008B9E0u, "script_saved_number_add", sub_0008B9E0, objects_glue_script_saved_number_add, RET_INT, objects_writes_decline },
    { 0x0008B900u, "script_saved_key_add", sub_0008B900, objects_glue_script_saved_key_add, RET_INT, objects_writes_decline },
    { 0x0008BF30u, "script_add_progress", sub_0008BF30, objects_glue_script_add_progress, RET_VOID, objects_writes_decline },
    { 0x00073A00u, "script_add_mission", sub_00073A00, objects_glue_script_add_mission, RET_VOID, objects_writes_decline },
    { 0x00089430u, "script_add_powerup", sub_00089430, objects_glue_script_add_powerup, RET_VOID, objects_writes_decline },
    { 0x00086BA0u, "script_add_player_ship", sub_00086BA0, objects_glue_script_add_player_ship, RET_VOID, objects_writes_decline },
    { 0x00084BB0u, "script_add_player", sub_00084BB0, objects_glue_script_add_player, RET_VOID, objects_writes_decline },
    { 0x000810E0u, "script_add_player_class", sub_000810E0, objects_glue_script_add_player_class, RET_VOID, objects_writes_decline },
    { 0x00080490u, "script_add_player_character", sub_00080490, objects_glue_script_add_player_character, RET_VOID, objects_writes_decline },
    { 0x0007B600u, "script_add_probe_manager", sub_0007B600, objects_glue_script_add_probe_manager, RET_VOID, objects_writes_decline },
    { 0x00139450u, "lua_is_table", sub_00139450, objects_glue_lua_is_table, RET_INT, objects_writes_none },
    { 0x00139410u, "lua_is_string", sub_00139410, objects_glue_lua_is_string, RET_INT, objects_writes_none },
    { 0x00139270u, "lua_unref_checked", sub_00139270, objects_glue_lua_unref, RET_VOID, objects_writes_lua_unref },
    { 0x00114540u, "lua_reference_pair_release", sub_00114540, objects_glue_lua_reference_pair_release, RET_VOID, objects_writes_lua_reference_pair_release },
    { 0x0011C0F0u, "lua_reference_holder_delete", sub_0011C0F0, objects_glue_lua_reference_holder_delete, RET_INT, objects_writes_decline },
    { 0x00114570u, "weapon_event_tell", sub_00114570, objects_glue_weapon_event_tell, RET_VOID, objects_writes_decline },
    { 0x00114630u, "lua_weapon_set_event_func", sub_00114630, objects_glue_lua_weapon_set_event_func, RET_INT, objects_writes_decline },
    { 0x0011C130u, "script_task_set_function", sub_0011C130, objects_glue_script_task_set_function, RET_VOID, objects_writes_decline },
    { 0x0011C180u, "script_task_message", sub_0011C180, objects_glue_script_task_message, RET_INT, objects_writes_decline },
    { 0x0011C2A0u, "script_task_find", sub_0011C2A0, objects_glue_script_task_find, RET_INT, objects_writes_decline },
    { 0x0011C320u, "script_timer_start", sub_0011C320, objects_glue_script_timer_start, RET_VOID, objects_writes_decline },
    { 0x00114330u, "mode_keeper_forget_asked", sub_00114330, objects_glue_mode_keeper_forget_asked, RET_VOID, objects_writes_decline },
    { 0x00113FF0u, "music_mode_set", sub_00113FF0, objects_glue_music_mode_set, RET_VOID, objects_writes_decline },
    { 0x00114160u, "music_override", sub_00114160, objects_glue_music_override, RET_VOID, objects_writes_decline },
    { 0x00133F50u, "dword_array_erase_inline", sub_00133F50, containers_glue_erase_133f50, RET_INT, containers_writes_erase_133f50 },
    { 0x0019E6E0u, "probe_table_find", sub_0019E6E0, containers_glue_probe_table_find, RET_INT, containers_writes_arg0_dword },
    { 0x001A1690u, "record_table_find", sub_001A1690, containers_glue_record_table_find, RET_INT, containers_writes_arg0_dword },
    { 0x000950C0u, "dword3_array_erase", sub_000950C0, containers_glue_dword3_array_erase, RET_INT, containers_writes_dword3_array_erase },
    { 0x000FACE0u, "node_list_erase", sub_000FACE0, containers_glue_node_list_erase, RET_INT, containers_writes_node_list_erase },
    { 0x00110B20u, "hooked_tree_erase", sub_00110B20, containers_glue_hooked_tree_erase, RET_INT, containers_writes_hooked_tree_erase },
    { 0x00110CF0u, "hooked_tree_erase_range", sub_00110CF0, containers_glue_hooked_tree_erase_range, RET_INT, objects_writes_decline },
    { 0x0011A060u, "destroy_236910", sub_0011A060, containers_glue_destroy_236910, RET_VOID, objects_writes_decline },
    { 0x001198D0u, "listener_give_body", sub_001198D0, containers_glue_listener_give_body, RET_VOID, objects_writes_decline },
    { 0x000DDF10u, "erase_six_lists", sub_000DDF10, containers_glue_erase_six_lists, RET_VOID, containers_writes_erase_six_lists },
    { 0x00050F30u, "reset_state", sub_00050F30, objects_glue_reset_state, RET_INT, objects_writes_reset_state },
    { 0x0007B9F0u, "scatter_copy", sub_0007B9F0, objects_glue_scatter_copy, RET_INT, objects_writes_scatter_copy },
    { 0x001AA960u, "unit_orthogonal_check", sub_001AA960, geometry_glue_unit_orthogonal_check, RET_INT, geometry_writes_unit_orthogonal_check },
    { 0x001AE890u, "init_scaled_a", sub_001AE890, small_glue_init_scaled_a, RET_VOID, small_writes_init_scaled_a },
    { 0x001AE8B0u, "init_scaled_b", sub_001AE8B0, small_glue_init_scaled_b, RET_VOID, small_writes_init_scaled_b },
    { 0x001AF470u, "init_cos_a", sub_001AF470, small_glue_init_cos_a, RET_VOID, small_writes_init_cos_a },
    { 0x001AF480u, "init_cos_b", sub_001AF480, small_glue_init_cos_b, RET_VOID, small_writes_init_cos_b },
    { 0x001AE330u, "init_class_a", sub_001AE330, small_glue_init_class_a, RET_INT, small_writes_init_class_a },
    { 0x001AE4B0u, "init_class_b", sub_001AE4B0, small_glue_init_class_b, RET_INT, small_writes_init_class_b },
    { 0x001AE6F0u, "init_class_c", sub_001AE6F0, small_glue_init_class_c, RET_INT, small_writes_init_class_c },
    { 0x001AE720u, "init_class_d", sub_001AE720, small_glue_init_class_d, RET_INT, small_writes_init_class_d },
    { 0x001AE760u, "init_class_e", sub_001AE760, small_glue_init_class_e, RET_INT, small_writes_init_class_e },
    { 0x001AE7A0u, "init_class_f", sub_001AE7A0, small_glue_init_class_f, RET_INT, small_writes_init_class_f },
    { 0x001AE7F0u, "init_class_g", sub_001AE7F0, small_glue_init_class_g, RET_INT, small_writes_init_class_g },
    { 0x001AE850u, "init_class_h", sub_001AE850, small_glue_init_class_h, RET_INT, small_writes_init_class_h },
    { 0x001AE430u, "init_floats_a", sub_001AE430, small_glue_init_floats_a, RET_VOID, small_writes_init_floats_a },
    { 0x001AE530u, "init_floats_b", sub_001AE530, small_glue_init_floats_b, RET_VOID, small_writes_init_floats_b },
    { 0x001AE8D0u, "init_ptrs_a", sub_001AE8D0, small_glue_init_ptrs_a, RET_INT, small_writes_init_ptrs_a },
    { 0x001AE900u, "init_ptrs_b", sub_001AE900, small_glue_init_ptrs_b, RET_INT, small_writes_init_ptrs_b },
    { 0x001AE930u, "init_ptrs_c", sub_001AE930, small_glue_init_ptrs_c, RET_INT, small_writes_init_ptrs_c },
    { 0x001AE960u, "init_ptrs_d", sub_001AE960, small_glue_init_ptrs_d, RET_INT, small_writes_init_ptrs_d },
    { 0x001AE990u, "init_ptrs_e", sub_001AE990, small_glue_init_ptrs_e, RET_INT, small_writes_init_ptrs_e },
    { 0x001AEB80u, "link_free_a", sub_001AEB80, small_glue_link_free_a, RET_INT, small_writes_link_free_a },
    { 0x001AF490u, "link_free_b", sub_001AF490, small_glue_link_free_b, RET_INT, small_writes_link_free_b },
    { 0x001AF4B0u, "link_free_c", sub_001AF4B0, small_glue_link_free_c, RET_INT, small_writes_link_free_c },
    { 0x001AF4D0u, "link_free_d", sub_001AF4D0, small_glue_link_free_d, RET_INT, small_writes_link_free_d },
    { 0x001AF6E0u, "link_free_e", sub_001AF6E0, small_glue_link_free_e, RET_INT, small_writes_link_free_e },
    { 0x001AF740u, "link_free_f", sub_001AF740, small_glue_link_free_f, RET_INT, small_writes_link_free_f },
    { 0x001AE3F0u, "set_boot_a", sub_001AE3F0, small_glue_set_boot_a, RET_VOID, small_writes_set_boot_a },
    { 0x001AE400u, "set_boot_b", sub_001AE400, small_glue_set_boot_b, RET_VOID, small_writes_set_boot_b },
    { 0x001AE410u, "set_boot_c", sub_001AE410, small_glue_set_boot_c, RET_VOID, small_writes_set_boot_c },
    { 0x001AE420u, "set_boot_d", sub_001AE420, small_glue_set_boot_d, RET_VOID, small_writes_set_boot_d },
    { 0x001AEF30u, "set_boot_e", sub_001AEF30, small_glue_set_boot_e, RET_VOID, small_writes_set_boot_e },
    { 0x001AEF40u, "set_boot_f", sub_001AEF40, small_glue_set_boot_f, RET_VOID, small_writes_set_boot_f },
    { 0x00166490u, "get_static_a", sub_00166490, small_glue_get_static_a, RET_INT, small_writes_none },
    { 0x001707A0u, "get_static_b", sub_001707A0, small_glue_get_static_b, RET_INT, small_writes_none },
    { 0x001853A0u, "get_static_c", sub_001853A0, small_glue_get_static_c, RET_INT, small_writes_none },
    { 0x0018F7C0u, "get_static_d", sub_0018F7C0, small_glue_get_static_d, RET_INT, small_writes_none },
    { 0x001A5AF0u, "get_static_e", sub_001A5AF0, small_glue_get_static_e, RET_INT, small_writes_none },
    { 0x001A9D70u, "get_static_f", sub_001A9D70, small_glue_get_static_f, RET_INT, small_writes_none },
    { 0x001A9E80u, "get_static_g", sub_001A9E80, small_glue_get_static_g, RET_INT, small_writes_none },
    { 0x001AE390u, "init_cubic_a", sub_001AE390, small_glue_init_cubic_a, RET_VOID, small_writes_init_cubic_a },
    { 0x001AE3C0u, "init_cubic_b", sub_001AE3C0, small_glue_init_cubic_b, RET_VOID, small_writes_init_cubic_b },
    { 0x001AE5D0u, "init_cubic_c", sub_001AE5D0, small_glue_init_cubic_c, RET_VOID, small_writes_init_cubic_c },
    { 0x001AEFC0u, "init_free_records", sub_001AEFC0, small_glue_init_free_records, RET_INT, small_writes_init_free_records },
    { 0x00089C70u, "set_state_three", sub_00089C70, small_glue_set_state_three, RET_VOID, small_writes_set_state_three },
    { 0x000E0A30u, "clear_far_flag", sub_000E0A30, small_glue_clear_far_flag, RET_VOID, small_writes_clear_far_flag },
    { 0x00042620u, "set_target_word", sub_00042620, small_glue_set_target_word, RET_INT, small_writes_set_target_word },
    { 0x0012B600u, "get_status_byte", sub_0012B600, small_glue_get_status_byte, RET_AL, small_writes_none },
    { 0x001AA930u, "init_descriptor_block", sub_001AA930, small_glue_init_descriptor_block, RET_INT, small_writes_init_descriptor_block },
    { 0x0002DDE0u, "flags_any_nine", sub_0002DDE0, small_glue_flags_any_nine, RET_INT, small_writes_none },
    { 0x000816A0u, "tail_next_noop", sub_000816A0, small_glue_tail_next_noop, RET_VOID, small_writes_tail_next_noop },
    { 0x00081940u, "nothing_holds_back", sub_00081940, small_glue_nothing_holds_back, RET_INT, small_writes_none },
    { 0x00135A50u, "set_target_f50", sub_00135A50, small_glue_set_target_f50, RET_INT, small_writes_target_f50 },
    { 0x00135A60u, "set_target_f4c", sub_00135A60, small_glue_set_target_f4c, RET_INT, small_writes_target_f4c },
    { 0x001AE6E0u, "clear_boot_block", sub_001AE6E0, small_glue_clear_boot_block, RET_INT, small_writes_clear_boot_block },
    { 0x001AE5B0u, "init_cos_84", sub_001AE5B0, small_glue_init_cos_84, RET_VOID, small_writes_init_cos_84 },
    { 0x001AE630u, "init_table", sub_001AE630, small_glue_init_table, RET_INT, small_writes_init_table },
    { 0x000DDCE0u, "bitmap_clear_fwd", sub_000DDCE0, small_glue_bitmap_clear_fwd, RET_INT, small_writes_bitmap_clear_fwd },
    { 0x0019F2B0u, "bitmap_clear_span", sub_0019F2B0, small_glue_bitmap_clear_span, RET_INT, small_writes_bitmap_clear_span },
    { 0x000BB5E0u, "set_class_231630", sub_000BB5E0, small_glue_set_class_231630, RET_VOID, small_writes_class_word },
    { 0x000BB690u, "get_field_38", sub_000BB690, small_glue_get_field_38, RET_INT, small_writes_none },
    { 0x000D3230u, "get_static_24bae8", sub_000D3230, small_glue_get_static_24bae8, RET_INT, small_writes_none },
    { 0x000D3240u, "get_size_48b0", sub_000D3240, small_glue_get_size_48b0, RET_INT, small_writes_none },
    { 0x000D9BF0u, "get_global_250b10", sub_000D9BF0, small_glue_get_global_250b10, RET_INT, small_writes_none },
    { 0x000E4D40u, "identity_self", sub_000E4D40, small_glue_identity_self, RET_INT, small_writes_none },
    { 0x000F81C0u, "stamp_285d18", sub_000F81C0, small_glue_stamp_285d18, RET_VOID, small_writes_global_285d18 },
    { 0x000FBC90u, "set_global_285da4", sub_000FBC90, small_glue_set_global_285da4, RET_VOID, small_writes_global_285da4 },
    { 0x000FBCA0u, "clear_global_285da4", sub_000FBCA0, small_glue_clear_global_285da4, RET_VOID, small_writes_global_285da4 },
    { 0x00181460u, "set_class_23d78c", sub_00181460, small_glue_set_class_23d78c, RET_VOID, small_writes_class_word },
    { 0x001A4250u, "set_class_240120", sub_001A4250, small_glue_set_class_240120, RET_VOID, small_writes_class_word },
    { 0x00082570u, "set_field_60", sub_00082570, small_glue_set_field_60, RET_INT, small_writes_field_60 },
    { 0x00082580u, "set_field_64", sub_00082580, small_glue_set_field_64, RET_INT, small_writes_field_64 },
    { 0x00082590u, "set_field_68", sub_00082590, small_glue_set_field_68, RET_INT, small_writes_field_68 },
    { 0x000BBD10u, "stamp_class_pair", sub_000BBD10, small_glue_stamp_class_pair, RET_VOID, small_writes_self_0_8 },
    { 0x000DB940u, "set_ref_flag_db940", sub_000DB940, small_glue_set_ref_flag_db940, RET_INT, small_writes_ref_flag_db940 },
    { 0x00122C50u, "set_global_f_2591a8", sub_00122C50, small_glue_set_global_f_2591a8, RET_VOID, small_writes_global_f_2591a8 },
    { 0x001AA1D0u, "construct_1aa1d0", sub_001AA1D0, small_glue_construct_1aa1d0, RET_INT, small_writes_construct_1aa1d0 },
    { 0x001A4210u, "construct_1a4210", sub_001A4210, small_glue_construct_1a4210, RET_INT, small_writes_construct_1a4210 },
    { 0x000D3290u, "fill_stride_slots", sub_000D3290, small_glue_fill_stride_slots, RET_INT, small_writes_fill_stride_slots },
    { 0x0010DC80u, "vertex_total", sub_0010DC80, small_glue_vertex_total, RET_INT, leaves_writes_none },
    { 0x00089A20u, "construct_record_object", sub_00089A20, objects_glue_construct_record_object, RET_INT, objects_writes_construct_record_object },
    { 0x000D36C0u, "construct_pending_array", sub_000D36C0, objects_glue_construct_pending_array, RET_INT, objects_writes_construct_pending_array },
    { 0x000E9DD0u, "construct_range_object", sub_000E9DD0, objects_glue_construct_range_object, RET_INT, objects_writes_construct_range_object },
    { 0x000AF5B0u, "construct_ptr_array", sub_000AF5B0, objects_glue_construct_ptr_array_af5b0, RET_INT, objects_writes_construct_ptr_array_af5b0 },
    { 0x000AA4F0u, "object_rotation", sub_000AA4F0, objects_glue_object_rotation, RET_INT, objects_writes_decline },
    { 0x000A9AA0u, "watched_handles_drop", sub_000A9AA0, objects_glue_watched_handles_drop, RET_VOID, objects_writes_decline },
    { 0x0005AAC0u, "watching_table_message", sub_0005AAC0, objects_glue_watching_table_message, RET_VOID, objects_writes_decline },
    { 0x000AF9C0u, "reused_object_start", sub_000AF9C0, objects_glue_reused_object_start, RET_VOID, objects_writes_decline },
    { 0x000AF7B0u, "level_effects_take_down", sub_000AF7B0, objects_glue_level_effects_take_down, RET_VOID, objects_writes_decline },
    { 0x000AFA60u, "level_effects_construct", sub_000AFA60, objects_glue_level_effects_construct, RET_INT, objects_writes_decline },
    { 0x000CE8A0u, "lookup_flag", sub_000CE8A0, containers_glue_lookup_flag, RET_INT, containers_writes_lookup_flag },
    { 0x000E36C0u, "map_insert_via_slots", sub_000E36C0, arrays_glue_map_insert_via_slots, RET_INT, arrays_writes_map_insert_via_slots },
    { 0x0008A8E0u, "find_record_slot", sub_0008A8E0, arrays_glue_find_record_slot, RET_INT, arrays_writes_find_record_slot },
    { 0x0008B1E0u, "record72_add", sub_0008B1E0, arrays_glue_record72_add, RET_INT, arrays_writes_record72_add },
    { 0x0008A970u, "insert_record_gap", sub_0008A970, arrays_glue_insert_record_gap, RET_INT, arrays_writes_insert_record_gap },
    { 0x000363B0u, "erase_record_gap", sub_000363B0, arrays_glue_erase_record_gap, RET_INT, arrays_writes_erase_record_gap },
    { 0x000675D0u, "insert_record_gap64", sub_000675D0, arrays_glue_insert_record_gap64, RET_INT, arrays_writes_insert_record_gap64 },
    { 0x000680E0u, "rebuild_spawn_vector", sub_000680E0, arrays_glue_rebuild_spawn_vector, RET_INT, arrays_writes_rebuild_spawn_vector },
    { 0x000EC3E0u, "quantize_pair", sub_000EC3E0, small_glue_quantize_pair, RET_INT, small_writes_quantize_pair },
    { 0x0005BEB0u, "spring_step", sub_0005BEB0, objects_glue_spring_step, RET_VOID, objects_writes_spring },
    { 0x000B8B30u, "vec4_transform_point_sse", sub_000B8B30, matrix_glue_vec4_transform_point_sse, RET_INT, matrix_writes_vec4 },
    { 0x000C7F70u, "mat4_multiply_affine_sse", sub_000C7F70, matrix_glue_multiply_affine_sse, RET_INT, matrix_writes_mat4 },
    { 0x001DF9B0u, "mat4_multiply_full", sub_001DF9B0, matrix_glue_multiply_full, RET_INT, matrix_writes_multiply_full },
    { 0x0004A330u, "byte_5c", sub_0004A330, objects_glue_byte_5c, RET_INT, objects_writes_none },
    { 0x00047260u, "record38_copy", sub_00047260, objects_glue_record38_copy, RET_INT, objects_writes_ecx_38 },
    { 0x000E2300u, "construct_e2300", sub_000E2300, objects_glue_construct_e2300, RET_INT, objects_writes_construct_e2300 },
    { 0x0006D510u, "value_list_erase_range", sub_0006D510, containers_glue_value_list_erase_range, RET_INT, containers_writes_value_list_erase_range },
    { 0x000B8690u, "quat_to_mat3x4", sub_000B8690, matrix_glue_quat_to_mat3x4, RET_INT, matrix_writes_mat3x4 },
    { 0x000C0BF0u, "quat_multiply_sse", sub_000C0BF0, matrix_glue_quat_multiply_sse, RET_INT, matrix_writes_vec4 },
    { 0x000C0DB0u, "vec3_rotate_by_quat_sse", sub_000C0DB0, matrix_glue_rotate_by_quat_sse, RET_INT, matrix_writes_vec4 },
    { 0x00189A10u, "indexed_shape_transform", sub_00189A10, matrix_glue_indexed_shape_transform, RET_INT, matrix_writes_indexed_shape_transform },
    { 0x00184770u, "copy_shape_fields", sub_00184770, matrix_glue_copy_shape_fields, RET_INT, matrix_writes_copy_shape_fields },
    { 0x000D5710u, "mat3_to_quat", sub_000D5710, vecmath_glue_mat3_to_quat, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x000D5EC0u, "quat_rebuild_from_direction", sub_000D5EC0, vecmath_glue_quat_rebuild, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x00104820u, "directed_object_point", sub_00104820, vecmath_glue_directed_object_point, RET_VOID, vecmath_writes_directed_object_point },
    { 0x00040890u, "dword_array_make_room", sub_00040890, containers_glue_make_room, RET_INT, containers_writes_make_room },
    { 0x00109FA0u, "list_ac_remove", sub_00109FA0, containers_glue_list_ac_remove, RET_VOID, containers_writes_list_ac_remove },
    { 0x0010A260u, "list_ac_append", sub_0010A260, containers_glue_list_ac_append, RET_VOID, containers_writes_list_ac_append },
    { 0x0010C650u, "array28_insert", sub_0010C650, containers_glue_array28_insert, RET_INT, containers_writes_array28_insert },
    { 0x00110360u, "dword_array_append", sub_00110360, containers_glue_dword_array_append, RET_INT, containers_writes_dword_array_append },
    { 0x000E62E0u, "kind_is_3", sub_000E62E0, objects_glue_kind_is_3, RET_INT, objects_writes_none },
    { 0x000E6310u, "kind_is_2", sub_000E6310, objects_glue_kind_is_2, RET_INT, objects_writes_none },
    { 0x000EA010u, "item_register", sub_000EA010, objects_glue_item_register, RET_INT, objects_writes_item_register },
    { 0x000E9ED0u, "pool_entry_init", sub_000E9ED0, objects_glue_pool_entry_init, RET_INT, objects_writes_pool_entry },
    { 0x000E7000u, "entry_pool_add", sub_000E7000, objects_glue_entry_pool_add, RET_INT, objects_writes_entry_pool_add },
    { 0x000C7FF0u, "mat4_multiply_inverse_rigid_sse", sub_000C7FF0, matrix_glue_multiply_inverse_rigid_sse, RET_INT, matrix_writes_mat4 },
    { 0x00012070u, "float_1c", sub_00012070, small_glue_float_1c, RET_ST0, small_writes_none },
    { 0x000120F0u, "dword_50", sub_000120F0, small_glue_dword_50, RET_INT, small_writes_none },
    { 0x0012C4D0u, "dword_20", sub_0012C4D0, small_glue_dword_20, RET_INT, small_writes_none },
    { 0x00066820u, "nonzero_40", sub_00066820, small_glue_nonzero_40, RET_INT, small_writes_none },
    { 0x00066830u, "zero_word_28", sub_00066830, small_glue_zero_word_28, RET_INT, small_writes_none },
    { 0x0008C1B0u, "nonzero_10c", sub_0008C1B0, small_glue_nonzero_10c, RET_INT, small_writes_none },
    { 0x00017510u, "addr_334", sub_00017510, small_glue_addr_334, RET_INT, small_writes_none },
    { 0x000C2270u, "const_7", sub_000C2270, small_glue_const_7, RET_INT, small_writes_none },
    { 0x000C2370u, "const_5", sub_000C2370, small_glue_const_5, RET_INT, small_writes_none },
    { 0x00011F20u, "child_10_plus_2c", sub_00011F20, small_glue_child_10_plus_2c, RET_INT, small_writes_none },
    { 0x0012AA40u, "parent_4_field_28", sub_0012AA40, small_glue_parent_4_field_28, RET_INT, small_writes_none },
    { 0x0012AA50u, "body_layer_name", sub_0012AA50, small_glue_body_layer_name, RET_INT, small_writes_none },
    { 0x000DB270u, "owner_4a28_field_4b4", sub_000DB270, small_glue_owner_4a28_field_4b4, RET_INT, small_writes_none },
    { 0x00164CE0u, "pair_first", sub_00164CE0, small_glue_pair_first, RET_INT, small_writes_none },
    { 0x00164CF0u, "pair_second", sub_00164CF0, small_glue_pair_second, RET_INT, small_writes_none },
    { 0x00164CC0u, "pair_next_index", sub_00164CC0, small_glue_pair_next_index, RET_INT, small_writes_none },
    { 0x000E17E0u, "find_record_f0", sub_000E17E0, small_glue_find_record_f0, RET_INT, small_writes_none },
    { 0x000E8270u, "integrate_1c", sub_000E8270, small_glue_integrate_1c, RET_VOID, small_writes_ecx_1c_4 },
    { 0x0005EA80u, "copy_16", sub_0005EA80, small_glue_copy_16, RET_INT, small_writes_ecx_16 },
    { 0x000F34D0u, "lod_index", sub_000F34D0, small_glue_lod_index, RET_INT, small_writes_none },
    { 0x0012ACD0u, "attribute_lookup", sub_0012ACD0, containers_glue_attribute_lookup, RET_INT, containers_writes_arg0_dword },
    { 0x0012D350u, "node_attribute_4", sub_0012D350, containers_glue_node_attribute_4, RET_INT, small_writes_none },
    { 0x00111650u, "list_message", sub_00111650, containers_glue_list_message, RET_INT, containers_writes_list_message },
    { 0x000C7CA0u, "const_0", sub_000C7CA0, small_glue_const_0, RET_INT, small_writes_none },
    { 0x0011CAC0u, "flags_235c84", sub_0011CAC0, small_glue_flags_235c84, RET_INT, small_writes_none },
    { 0x000DA870u, "field_10_if_4", sub_000DA870, small_glue_field_10_if_4, RET_INT, small_writes_none },
    { 0x000CB240u, "has_flags_7c", sub_000CB240, small_glue_has_flags_7c, RET_INT, small_writes_none },
    { 0x00136150u, "record24_field_14", sub_00136150, small_glue_record24_field_14, RET_INT, small_writes_none },
    { 0x00017440u, "is_message_17440", sub_00017440, small_glue_is_message_17440, RET_INT, small_writes_none },
    { 0x000DC740u, "in_record40_table", sub_000DC740, small_glue_in_record40_table, RET_INT, small_writes_none },
    { 0x000DB8C0u, "message_record40", sub_000DB8C0, small_glue_message_record40, RET_INT, small_writes_none },
    { 0x000DAB80u, "owned_at_18_delete", sub_000DAB80, small_glue_owned_at_18_delete, RET_VOID, small_writes_decline },
    { 0x000DB150u, "title_first_loaded", sub_000DB150, small_glue_title_first_loaded, RET_INT, small_writes_decline },
    { 0x000DCD40u, "loader_file_opened", sub_000DCD40, small_glue_loader_file_opened, RET_VOID, small_writes_loader_file_opened },
    { 0x000DDC70u, "block_request_take_back", sub_000DDC70, small_glue_block_request_take_back, RET_VOID, small_writes_decline },
    { 0x00135EA0u, "filters_interact", sub_00135EA0, small_glue_filters_interact, RET_INT, small_writes_arg0_byte },
    { 0x00136080u, "ray_may_hit_part", sub_00136080, small_glue_ray_may_hit_part, RET_INT, small_writes_arg0_byte },
    { 0x000C0A60u, "point_velocity", sub_000C0A60, matrix_glue_point_velocity, RET_INT, matrix_writes_arg1_vec4 },
    { 0x000F9270u, "pair_set_add", sub_000F9270, containers_glue_pair_set_add, RET_INT, containers_writes_pair_set_add },
    { 0x000F9020u, "pair_set_drain", sub_000F9020, containers_glue_pair_set_drain, RET_VOID, small_writes_decline },
    { 0x000F9FF0u, "pair_set_destroy", sub_000F9FF0, containers_glue_pair_set_destroy, RET_VOID, containers_writes_pair_set_destroy },
    { 0x000FEE80u, "pair_subject_tell", sub_000FEE80, containers_glue_pair_subject_tell, RET_VOID, small_writes_decline },
    { 0x000B7870u, "closest_point_on_segment", sub_000B7870, matrix_glue_closest_point_on_segment, RET_INT, matrix_writes_arg3_vec4 },
    { 0x000B76A0u, "closest_points_of_lines", sub_000B76A0, matrix_glue_closest_points_of_lines, RET_VOID, matrix_writes_closest_points_of_lines },
    { 0x000B79A0u, "capsule_world_bounds", sub_000B79A0, matrix_glue_capsule_world_bounds, RET_INT, matrix_writes_arg2_box },
    { 0x000CCFF0u, "unpack_quat48", sub_000CCFF0, vecmath_glue_unpack_quat48, RET_INT, vecmath_writes_arg0_vec4 },
    { 0x00163E20u, "const_13", sub_00163E20, small_glue_const_13, RET_INT, small_writes_none },
    { 0x00013DB0u, "const_4", sub_00013DB0, small_glue_const_4, RET_INT, small_writes_none },
    { 0x000C0DA0u, "const_6", sub_000C0DA0, small_glue_const_6, RET_INT, small_writes_none },
    { 0x0004F510u, "self", sub_0004F510, small_glue_self, RET_INT, small_writes_none },
    { 0x0003BF80u, "byte_getter", sub_0003BF80, small_glue_byte_getter, RET_AL, small_writes_none },
    { 0x0014A2F0u, "update_if_less", sub_0014A2F0, small_glue_update_if_less, RET_INT, small_writes_update_if_less },
    { 0x0014A1D0u, "update_pair_if_less", sub_0014A1D0, small_glue_update_pair_if_less, RET_INT, small_writes_update_pair_if_less },
    { 0x000B40B4u, "neg_scaled_i64", sub_000B40B4, vecmath_glue_neg_scaled_i64, RET_INT, vecmath_writes_neg_scaled_i64 },
    { 0x00143034u, "indirect_get", sub_00143034, small_glue_indirect_get, RET_INT, small_writes_none },
    { 0x00143583u, "indirect_pointer_get", sub_00143583, small_glue_indirect_pointer_get, RET_INT, small_writes_none },
    { 0x0014356Fu, "query_performance_frequency", sub_0014356F, small_glue_query_performance_frequency, RET_INT, small_writes_query_performance_frequency },
    { 0x0013F84Bu, "frnd", sub_0013F84B, small_glue_frnd, RET_ST0, small_writes_frnd },
    { 0x001E0180u, "float_to_i32", sub_001E0180, small_glue_float_to_i32, RET_INT, small_writes_none },
    { 0x001DD430u, "resource_type_status", sub_001DD430, small_glue_resource_type_status, RET_INT, small_writes_none },
    { 0x00197160u, "lua_token_index", sub_00197160, strcrc_glue_lua_token_index, RET_INT, strcrc_writes_lua_token_index },
    { 0x00197470u, "tag_dispatch", sub_00197470, small_glue_tag_dispatch, RET_INT, small_writes_none },
    { 0x00190BD0u, "indexed_read", sub_00190BD0, small_glue_indexed_read, RET_INT, small_writes_none },
    { 0x00197A90u, "list_search", sub_00197A90, small_glue_list_search, RET_INT, small_writes_none },
    { 0x0019FD10u, "list_sum", sub_0019FD10, small_glue_list_sum, RET_INT, small_writes_none },
    { 0x0020C8F0u, "state_update", sub_0020C8F0, objects_glue_state_update, RET_INT, objects_writes_state_update },
    { 0x000A9DE0u, "addr_10", sub_000A9DE0, small_glue_addr_10, RET_INT, small_writes_none },
    { 0x00011FE0u, "addr_60", sub_00011FE0, small_glue_addr_60, RET_INT, small_writes_none },
    { 0x00017500u, "addr_274", sub_00017500, small_glue_addr_274, RET_INT, small_writes_none },
    { 0x00013D80u, "addr_28c", sub_00013D80, small_glue_addr_28c, RET_INT, small_writes_none },
    { 0x00013D90u, "addr_348", sub_00013D90, small_glue_addr_348, RET_INT, small_writes_none },
    { 0x00081800u, "body_field_18", sub_00081800, small_glue_body_field_18, RET_ST0, small_writes_none },
    { 0x00081820u, "body_field_1c", sub_00081820, small_glue_body_field_1c, RET_ST0, small_writes_none },
    { 0x000B8870u, "quat_from_rotation_matrix", sub_000B8870, matrix_glue_quat_from_rotation_matrix, RET_VOID, matrix_writes_quat_from_rotation_matrix },
    { 0x00119470u, "point_in_matrix_cube", sub_00119470, matrix_glue_point_in_matrix_cube, RET_INT, small_writes_none },
    { 0x0006F690u, "area_filter_accepts", sub_0006F690, matrix_glue_area_filter_accepts, RET_AL, small_writes_none },
    { 0x00065E70u, "point_outside_volumes", sub_00065E70, matrix_glue_point_outside_volumes, RET_AL, small_writes_none },
    { 0x0007DDD0u, "body_field_78", sub_0007DDD0, small_glue_body_field_78, RET_ST0, small_writes_none },
    { 0x00081840u, "body_height", sub_00081840, small_glue_body_height, RET_ST0, small_writes_none },
    { 0x00132140u, "global_286884_field_10", sub_00132140, small_glue_global_286884_field_10, RET_ST0, small_writes_none },
    { 0x0007E0D0u, "const_22c87c", sub_0007E0D0, small_glue_const_22c87c, RET_ST0, small_writes_none },
    { 0x00111AA0u, "inner_field_bc", sub_00111AA0, small_glue_inner_field_bc, RET_ST0, small_writes_none },
    { 0x00109D30u, "first_entry_float_or_one", sub_00109D30, small_glue_first_entry_float_or_one, RET_ST0, small_writes_none },
    { 0x001A16F0u, "keyed_span", sub_001A16F0, containers_glue_keyed_span, RET_ST0, containers_writes_arg0_slot },
    { 0x00102510u, "text_line_break", sub_00102510, containers_glue_text_line_break, RET_INT, containers_writes_text_line_break },
    { 0x001A1740u, "wide_keyed_span", sub_001A1740, containers_glue_wide_keyed_span, RET_ST0, containers_writes_arg0_slot },
    { 0x001A1790u, "key_list_span", sub_001A1790, containers_glue_key_list_span, RET_ST0, containers_writes_arg0_slot },
    { 0x00103130u, "text_flow", sub_00103130, containers_glue_text_flow, RET_INT, containers_writes_text_flow },
    { 0x00101530u, "text_label_place", sub_00101530, containers_glue_text_label_place, RET_VOID, containers_writes_text_label_place },
    { 0x000B7370u, "construct_extent_node", sub_000B7370, nodes_glue_construct_extent_node, RET_INT, nodes_writes_ecx_20b },
    { 0x0018D070u, "quat_scale_to_unit_xyz", sub_0018D070, matrix_glue_quat_scale_to_unit_xyz, RET_VOID, matrix_writes_arg0_vec4 },
    { 0x0006F340u, "stored_float_compare", sub_0006F340, small_glue_stored_float_compare, RET_INT, small_writes_none },
    { 0x000C82D0u, "mat3_transform3_transposed", sub_000C82D0, geometry_glue_mat3_transform3_transposed, RET_VOID, geometry_writes_ecx_48 },
    { 0x000C8380u, "mat3_change_frame", sub_000C8380, geometry_glue_mat3_change_frame, RET_INT, geometry_writes_ecx_48 },
    { 0x000951B0u, "timed_list_age", sub_000951B0, containers_glue_timed_list_age, RET_VOID, containers_writes_timed_list_age },
    { 0x0003C2F0u, "id_timer_list_age", sub_0003C2F0, lists_glue_id_timer_list_age, RET_VOID, lists_writes_id_timer_list_age },
    { 0x0002FAF0u, "value_list_remove", sub_0002FAF0, lists_glue_value_list_remove, RET_INT, lists_writes_value_list_remove },
    { 0x0002FDB0u, "character_list_remove", sub_0002FDB0, lists_glue_character_list_remove, RET_VOID, lists_writes_character_list_remove },
    { 0x000389A0u, "value_list_insert_copies", sub_000389A0, lists_glue_value_list_insert_copies, RET_VOID, lists_writes_value_list_insert_copies },
    { 0x00039590u, "list_record_vector_open_gap", sub_00039590, lists_glue_list_record_vector_open_gap, RET_VOID, objects_writes_decline },
    { 0x0003C2A0u, "intrusive_run_free", sub_0003C2A0, lists_glue_intrusive_run_free, RET_VOID, lists_writes_intrusive_run_free },
    { 0x0003C410u, "id_timer_list_delete", sub_0003C410, lists_glue_id_timer_list_delete, RET_INT, lists_writes_id_timer_list_delete },
    { 0x00092A40u, "spread_list_fill", sub_00092A40, rng_glue_spread_list_fill, RET_VOID, rng_writes_spread_list_fill },
    { 0x000FC120u, "ease_blend_step", sub_000FC120, containers_glue_ease_blend_step, RET_VOID, containers_writes_ease_blend_step },
    { 0x000F8950u, "scaled_by_285d58", sub_000F8950, small_glue_scaled_by_285d58, RET_ST0, small_writes_none },
    { 0x000F8960u, "scaled_by_285d5c", sub_000F8960, small_glue_scaled_by_285d5c, RET_ST0, small_writes_none },
    { 0x000D4D50u, "points_within_tolerance", sub_000D4D50, vecmath_glue_points_within_tolerance, RET_INT, vecmath_writes_none },
    { 0x000D4CF0u, "vec2_within_tolerance", sub_000D4CF0, vecmath_glue_vec2_within_tolerance, RET_INT, vecmath_writes_none },
    { 0x000C8490u, "box_mass_properties", sub_000C8490, vecmath_glue_box_mass_properties, RET_INT, vecmath_writes_box_mass_properties },
    { 0x00011FF0u, "float_6c", sub_00011FF0, small_glue_float_6c, RET_ST0, small_writes_none },
    { 0x00012030u, "zero_18", sub_00012030, small_glue_zero_18, RET_INT, small_writes_none },
    { 0x0012AC10u, "nothing_3args", sub_0012AC10, small_glue_nothing_3args, RET_INT, small_writes_none },
    { 0x00043600u, "outer_from_14", sub_00043600, small_glue_outer_from_14, RET_INT, small_writes_none },
    { 0x00163F20u, "clear_44", sub_00163F20, small_glue_clear_44, RET_INT, small_writes_ecx_44_4 },
    { 0x00128B20u, "child_24_has_8", sub_00128B20, small_glue_child_24_has_8, RET_INT, small_writes_none },
    { 0x00011B80u, "child_10_set_38", sub_00011B80, small_glue_child_10_set_38, RET_INT, small_writes_child_10_38 },
    { 0x0012B7E0u, "is_message_12b7e0", sub_0012B7E0, small_glue_is_message_12b7e0, RET_INT, small_writes_none },
    { 0x0011A110u, "is_message_11a110", sub_0011A110, small_glue_is_message_11a110, RET_INT, small_writes_none },
    { 0x0007F380u, "is_message_7f380", sub_0007F380, small_glue_is_message_7f380, RET_INT, small_writes_none },
    { 0x000D78B0u, "copy48", sub_000D78B0, memstr_glue_copy48, RET_INT, memstr_writes_copy48 },
    { 0x00132070u, "layer_value", sub_00132070, small_glue_layer_value, RET_INT, small_writes_none },
    { 0x000E1B10u, "find_ptr_with_4", sub_000E1B10, small_glue_find_ptr_with_4, RET_INT, small_writes_none },
    { 0x000DA190u, "highest_bit", sub_000DA190, small_glue_highest_bit, RET_INT, small_writes_none },
    { 0x00128B80u, "position", sub_00128B80, small_glue_position, RET_INT, small_writes_arg0_12 },
    { 0x000DA1C0u, "bucket_unlink", sub_000DA1C0, small_glue_bucket_unlink, RET_INT, small_writes_bucket_unlink },
    { 0x000DB1F0u, "record40_owner", sub_000DB1F0, small_glue_record40_owner, RET_INT, small_writes_none },
    { 0x000E9E40u, "item_is_special", sub_000E9E40, objects_glue_item_is_special, RET_INT, small_writes_none },
    { 0x0012ADC0u, "parent_attribute", sub_0012ADC0, containers_glue_parent_attribute, RET_INT, small_writes_none },
    { 0x0007D3E0u, "body_owner_object", sub_0007D3E0, small_glue_body_owner_object, RET_INT, small_writes_none },
    { 0x0007D3D0u, "body_attribute_2", sub_0007D3D0, small_glue_body_attribute_2, RET_INT, small_writes_none },
    { 0x0007D3C0u, "body_attribute_2_set", sub_0007D3C0, small_glue_body_attribute_2_set, RET_VOID, objects_writes_decline },
    { 0x0007D420u, "body_set_active", sub_0007D420, small_glue_body_set_active, RET_VOID, objects_writes_decline },
    { 0x0012C3E0u, "offset_body_position", sub_0012C3E0, small_glue_offset_body_position, RET_VOID, small_writes_offset_body_position },
    { 0x000112D0u, "actor_member_current", sub_000112D0, small_glue_actor_member_current, RET_INT, small_writes_none },
    { 0x00135620u, "forward_to_held", sub_00135620, small_glue_forward_to_held, RET_INT, small_writes_forward_to_held },
    { 0x00121800u, "effect_part_place", sub_00121800, small_glue_effect_part_place, RET_VOID, small_writes_decline },
    { 0x001327F0u, "kept_body_position", sub_001327F0, small_glue_kept_body_position, RET_VOID, small_writes_kept_body_position },
    { 0x0012BA20u, "character_feet", sub_0012BA20, small_glue_character_feet, RET_VOID, small_writes_character_feet },
    { 0x0012BA80u, "character_put_feet", sub_0012BA80, small_glue_character_put_feet, RET_VOID, small_writes_decline },
    { 0x00124980u, "body_pair_position", sub_00124980, small_glue_body_pair_position, RET_VOID, small_writes_body_pair_position },
    { 0x001249E0u, "body_pair_orientation", sub_001249E0, small_glue_body_pair_orientation, RET_VOID, small_writes_body_pair_orientation },
    { 0x00135650u, "one_body_orientation", sub_00135650, small_glue_one_body_orientation, RET_VOID, small_writes_one_body_orientation },
    { 0x0012B810u, "proxy_zero_vector", sub_0012B810, small_glue_proxy_zero_vector, RET_INT, small_writes_arg0_12 },
    { 0x00135600u, "led_proxy_place", sub_00135600, small_glue_led_proxy_place, RET_VOID, small_writes_decline },
    { 0x00135630u, "led_proxy_turn", sub_00135630, small_glue_led_proxy_turn, RET_VOID, small_writes_decline },
    { 0x000AC230u, "heap_sift_up", sub_000AC230, containers_glue_heap_sift_up, RET_INT, containers_writes_heap_sift_up },
    { 0x000AC190u, "heap_pop", sub_000AC190, containers_glue_heap_pop, RET_INT, containers_writes_heap_pop },
    { 0x0005A280u, "clock_seconds", sub_0005A280, objects_glue_clock_seconds, RET_ST0, small_writes_none },
    { 0x000B8B00u, "vec3_no_nan", sub_000B8B00, vecmath_glue_vec3_no_nan, RET_INT, vecmath_writes_arg0_byte },
    { 0x00165040u, "const_15", sub_00165040, small_glue_const_15, RET_INT, small_writes_none },
    { 0x0018D910u, "display_rb_transforms_constant", sub_0018D910, small_glue_display_rb_transforms_constant, RET_INT, small_writes_none },
    { 0x00190AC0u, "short_span_index", sub_00190AC0, small_glue_short_span_index, RET_INT, small_writes_none },
    { 0x00190AD0u, "record_index_from_span", sub_00190AD0, small_glue_record_index_from_span, RET_INT, small_writes_none },
    { 0x00190E40u, "lookup_span_link", sub_00190E40, small_glue_lookup_span_link, RET_INT, small_writes_none },
    { 0x00195BB0u, "compare_record_kind", sub_00195BB0, small_glue_compare_record_kind, RET_INT, small_writes_none },
    { 0x00190C70u, "span_entry_kind_match", sub_00190C70, small_glue_span_entry_kind_match, RET_INT, small_writes_none },
    { 0x00190C00u, "span_table_value", sub_00190C00, small_glue_span_table_value, RET_INT, small_writes_none },
    { 0x0013F5C4u, "float_exponent_mask", sub_0013F5C4, small_glue_float_exponent_mask, RET_INT, small_writes_none },
    { 0x0013F551u, "set_stack_float_control", sub_0013F551, small_glue_set_stack_float_control, RET_INT, small_writes_stack_float_control },
    { 0x000B6B70u, "lowest_bit_index", sub_000B6B70, small_glue_lowest_bit_index, RET_INT, small_writes_none },
    { 0x00195B90u, "power_of_two_at_least", sub_00195B90, small_glue_power_of_two_at_least, RET_INT, small_writes_none },
    { 0x0013F420u, "zero_float_result", sub_0013F420, small_glue_zero_float_result, RET_ST0, small_writes_none },
    { 0x00015440u, "addr_2fc", sub_00015440, small_glue_addr_2fc, RET_INT, small_writes_none },
    { 0x0010D060u, "field_c_is", sub_0010D060, small_glue_field_c_is, RET_INT, small_writes_none },
    { 0x000120E0u, "ratio_d8_dc", sub_000120E0, small_glue_ratio_d8_dc, RET_ST0, small_writes_none },
    { 0x00017540u, "flags_by_f4", sub_00017540, small_glue_flags_by_f4, RET_INT, small_writes_none },
    { 0x0012ABF0u, "mode_check", sub_0012ABF0, small_glue_mode_check, RET_INT, small_writes_none },
    { 0x00111550u, "list_contains", sub_00111550, small_glue_list_contains, RET_INT, small_writes_none },
    { 0x000E1810u, "find_entry8", sub_000E1810, small_glue_find_entry8, RET_INT, small_writes_none },
    { 0x0011BA90u, "inherited_flags", sub_0011BA90, small_glue_inherited_flags, RET_INT, small_writes_ecx_ac_4 },
    { 0x00104700u, "handle_inherited_flags", sub_00104700, small_glue_handle_inherited_flags, RET_INT, small_writes_handle_ac_4 },
    { 0x00135F00u, "objects_interact", sub_00135F00, small_glue_objects_interact, RET_INT, small_writes_arg0_byte },
    { 0x00135F30u, "side_may_touch_part", sub_00135F30, small_glue_side_may_touch_part, RET_INT, small_writes_arg0_byte },
    { 0x0009D490u, "set_40", sub_0009D490, small_glue_set_40, RET_VOID, small_writes_ecx_40_16 },
    { 0x00136380u, "is_message_136380", sub_00136380, small_glue_is_message_136380, RET_INT, small_writes_none },
    { 0x00136C90u, "is_message_136c90", sub_00136C90, small_glue_is_message_136c90, RET_INT, small_writes_none },
    { 0x00133B20u, "is_message_133b20", sub_00133B20, small_glue_is_message_133b20, RET_INT, small_writes_none },
    { 0x00135970u, "is_message_135970", sub_00135970, small_glue_is_message_135970, RET_INT, small_writes_none },
    { 0x0008C190u, "type_flag_bit_clear", sub_0008C190, small_glue_type_flag_bit_clear, RET_INT, small_writes_none },
    { 0x000B6FF0u, "box_bounds_vectors", sub_000B6FF0, matrix_glue_box_bounds_vectors, RET_INT, matrix_writes_box_bounds_vectors },
    { 0x000B70B0u, "box_world_bounds", sub_000B70B0, matrix_glue_box_world_bounds, RET_INT, matrix_writes_arg2_box },
    { 0x000B70E0u, "box_support_vertex", sub_000B70E0, matrix_glue_box_support_vertex, RET_INT, matrix_writes_arg1_vec4 },
    { 0x000B0DD0u, "quad_buffer_add", sub_000B0DD0, objects_glue_quad_buffer_add, RET_INT, objects_writes_quad_buffer },
    { 0x000B1140u, "quad_buffer_add_centred", sub_000B1140, objects_glue_quad_buffer_add_centred, RET_INT, objects_writes_quad_buffer_add_centred },
    { 0x000B1020u, "quad_buffer_add_1colour", sub_000B1020, objects_glue_quad_buffer_add_1colour, RET_INT, objects_writes_quad_buffer },
    { 0x000B0DB0u, "quad_alpha_scale_set", sub_000B0DB0, objects_glue_quad_alpha_scale_set, RET_INT, objects_writes_quad_alpha_scale },
    { 0x000CE130u, "curve_sample", sub_000CE130, objects_glue_curve_sample, RET_INT, objects_writes_arg1_4 },
    { 0x00093310u, "sphere_transform", sub_00093310, matrix_glue_sphere_transform, RET_INT, matrix_writes_vec4 },
    { 0x000F6ED0u, "lod_blend", sub_000F6ED0, small_glue_lod_blend, RET_ST0, small_writes_arg0_98 },
    { 0x00121140u, "velocity_step", sub_00121140, objects_glue_velocity_step, RET_INT, objects_writes_arg1_vec3 },
    { 0x000D78C0u, "mat34_set_rotation_identity", sub_000D78C0, geometry_glue_mat34_set_rotation_identity, RET_VOID, geometry_writes_ecx_30 },
    { 0x00117320u, "flags_a8_bit4", sub_00117320, leaves_glue_flags_a8_bit4, RET_INT, leaves_writes_none },
    { 0x0011EFF0u, "flag_12d_or_flags_11c", sub_0011EFF0, leaves_glue_flag_12d_or_flags_11c, RET_INT, leaves_writes_none },
    { 0x000FD600u, "owner_reset_record_slots", sub_000FD600, records_glue_owner_reset_record_slots, RET_INT, records_writes_owner_reset_record_slots },
    { 0x000FF250u, "record_248_at", sub_000FF250, records_glue_record_248_at, RET_INT, leaves_writes_none },
    { 0x001347D0u, "frame_mirror", sub_001347D0, geometry_glue_frame_mirror, RET_INT, geometry_writes_ecx_c_24 },
    { 0x00043610u, "value_58_low_or_kind", sub_00043610, leaves_glue_value_58_low_or_kind, RET_INT, leaves_writes_none },
    { 0x0009A230u, "is_one_of_five_ids", sub_0009A230, ids_glue_is_one_of_five_ids, RET_INT, leaves_writes_none },
    { 0x000A8540u, "class_448598fe_is", sub_000A8540, ids_glue_class_448598fe_is, RET_INT, leaves_writes_none },
    { 0x000A4E60u, "class_e05ff757_is", sub_000A4E60, ids_glue_class_e05ff757_is, RET_INT, leaves_writes_none },
    { 0x000A2140u, "class_b0011e79_is", sub_000A2140, ids_glue_class_b0011e79_is, RET_INT, leaves_writes_none },
    { 0x0009A8C0u, "class_d995479a_is", sub_0009A8C0, ids_glue_class_d995479a_is, RET_INT, leaves_writes_none },
    { 0x000A1250u, "class_6460cab8_is", sub_000A1250, ids_glue_class_6460cab8_is, RET_AL, leaves_writes_none },
    { 0x000E8640u, "command_push4", sub_000E8640, leaves_glue_command_push4, RET_INT, leaves_writes_command_push4 },
    { 0x000F88F0u, "point_in_limits", sub_000F88F0, geometry_glue_point_in_limits, RET_INT, leaves_writes_none },
    { 0x000E65A0u, "handle_in_use", sub_000E65A0, handles_glue_handle_in_use, RET_INT, leaves_writes_none },
    { 0x00172640u, "record48_at", sub_00172640, arrays_glue_record48_at, RET_INT, leaves_writes_none },
    { 0x00011630u, "child_10_set_2c", sub_00011630, leaves_glue_child_10_set_2c, RET_INT, leaves_writes_child_10_set_2c },
    { 0x00011F40u, "child_28_set_48", sub_00011F40, leaves_glue_child_28_set_48, RET_INT, leaves_writes_child_28_set_48 },
    { 0x000C6FE0u, "ptr_array_compact", sub_000C6FE0, arrays_glue_ptr_array_compact, RET_VOID, arrays_writes_ptr_array_compact },
    { 0x00123760u, "record8_contains", sub_00123760, arrays_glue_record8_contains, RET_INT, leaves_writes_arg0_byte },
    { 0x000B8C00u, "mat34_rotate_vec", sub_000B8C00, geometry_glue_mat34_rotate_vec, RET_INT, leaves_writes_ecx_16 },
    { 0x000FDB40u, "list20_append", sub_000FDB40, lists_glue_list20_append, RET_INT, lists_writes_list20_append },
    { 0x00123640u, "set_direction_and_scalar", sub_00123640, leaves_glue_set_direction_and_scalar, RET_INT, leaves_writes_ecx_8_20 },
    { 0x000B75D0u, "segment_pick_end", sub_000B75D0, geometry_glue_segment_pick_end, RET_INT, geometry_writes_arg1_16 },
    { 0x0004F710u, "kind_d8_is_one_of_two", sub_0004F710, ids_glue_kind_d8_is_one_of_two, RET_INT, leaves_writes_none },
    { 0x0018A4E0u, "set_vec4_10", sub_0018A4E0, leaves_glue_set_vec4_10, RET_INT, leaves_writes_ecx_10_16 },
    { 0x0004F6F0u, "kind_d8_is_not_f1be7e52", sub_0004F6F0, ids_glue_kind_d8_is_not_f1be7e52, RET_INT, leaves_writes_none },
    { 0x0009C330u, "current_state_id", sub_0009C330, ids_glue_current_state_id, RET_INT, leaves_writes_none },
    { 0x00172630u, "record32_at", sub_00172630, arrays_glue_record32_at, RET_INT, leaves_writes_none },
    { 0x000FF180u, "record_248_float_14c", sub_000FF180, records_glue_record_248_float_14c, RET_ST0, leaves_writes_none },
    { 0x000B8B80u, "mat4_point_to_local", sub_000B8B80, geometry_glue_mat4_point_to_local, RET_INT, leaves_writes_ecx_16 },
    { 0x0006DC80u, "cooldown_elapsed", sub_0006DC80, timing_glue_cooldown_elapsed, RET_INT, timing_writes_ecx_58_4 },
    { 0x0009E0A0u, "activity_stamp_get", sub_0009E0A0, timing_glue_activity_stamp_get, RET_ST0, timing_writes_activity_stamp },
    { 0x0005BC30u, "blend_toward", sub_0005BC30, timing_glue_blend_toward, RET_INT, leaves_writes_ecx_8 },
    { 0x00017ED0u, "timer_then_drive", sub_00017ED0, timing_glue_timer_then_drive, RET_INT, leaves_writes_ecx_12 },
    { 0x0001A8A0u, "slot_70_has_20", sub_0001A8A0, arrays_glue_slot_70_has_20, RET_INT, leaves_writes_none },
    { 0x000E6410u, "handle_add_use", sub_000E6410, handles_glue_handle_add_use, RET_INT, handles_writes_handle_add_use },
    { 0x000E64F0u, "texture_header_make", sub_000E64F0, handles_glue_texture_header_make, RET_INT, handles_writes_texture_header_make },
    { 0x000E65D0u, "texture_data_ask", sub_000E65D0, handles_glue_texture_data_ask, RET_VOID, handles_writes_decline },
    { 0x000E5FF0u, "handle_owner_set_handle", sub_000E5FF0, handles_glue_handle_owner_set_handle, RET_INT, handles_writes_handle_owner_set_handle },
    { 0x000E5F30u, "shared_state_copy", sub_000E5F30, handles_glue_shared_state_copy, RET_INT, handles_writes_shared_state_copy },
    { 0x000E5B70u, "state_record_copy_construct", sub_000E5B70, handles_glue_state_record_copy_construct, RET_INT, handles_writes_state_record_copy_construct },
    { 0x000E5B50u, "state_record_clone", sub_000E5B50, handles_glue_state_record_clone, RET_INT, handles_writes_state_record_clone },
    { 0x000E6430u, "handle_release_use", sub_000E6430, handles_glue_handle_release_use, RET_INT, handles_writes_handle_release_use },
    { 0x000E60E0u, "state_record_destroy", sub_000E60E0, handles_glue_state_record_destroy, RET_VOID, handles_writes_state_record_destroy },
    { 0x000E5BE0u, "state_record_delete", sub_000E5BE0, handles_glue_state_record_delete, RET_INT, handles_writes_state_record_delete },
    { 0x000CE9A0u, "held_entries_resolve", sub_000CE9A0, handles_glue_held_entries_resolve, RET_VOID, handles_writes_decline },
    { 0x000F30C0u, "skin_store_slot_clear", sub_000F30C0, handles_glue_skin_store_slot_clear, RET_VOID, handles_writes_decline },
    { 0x000F7180u, "boned_model_forget", sub_000F7180, handles_glue_boned_model_forget, RET_VOID, handles_writes_decline },
    { 0x000F08B0u, "skinned_model_forget", sub_000F08B0, handles_glue_skinned_model_forget, RET_VOID, handles_writes_decline },
    { 0x000CE6C0u, "skin_slot_clear", sub_000CE6C0, handles_glue_skin_slot_clear, RET_VOID, handles_writes_decline },
    { 0x000F4670u, "segment_cross_height", sub_000F4670, geometry_glue_segment_cross_height, RET_INT, geometry_writes_segment_cross_height },
    { 0x000B0D20u, "lerp", sub_000B0D20, geometry_glue_lerp, RET_ST0, leaves_writes_none },
    { 0x00132900u, "position_from_attached", sub_00132900, leaves_glue_position_from_attached, RET_INT, leaves_writes_arg0_16 },
    { 0x00012A70u, "flags_by_f4", sub_00012A70, globals_glue_flags_by_f4, RET_INT, leaves_writes_none },
    { 0x000E2B90u, "clamp_sum_to_count", sub_000E2B90, geometry_glue_clamp_sum_to_count, RET_INT, leaves_writes_none },
    { 0x000E6720u, "bits_interleave", sub_000E6720, geometry_glue_bits_interleave, RET_INT, leaves_writes_none },
    { 0x000D3020u, "nonzero_0c", sub_000D3020, leaves_glue_nonzero_0c, RET_INT, leaves_writes_none },
    { 0x000F8C10u, "pair_set_find", sub_000F8C10, arrays_glue_pair_set_find, RET_INT, leaves_writes_none },
    { 0x000B7650u, "gather_tagged_points", sub_000B7650, leaves_glue_gather_tagged_points, RET_INT, leaves_writes_tagged_points },
    { 0x000A7050u, "copy_20", sub_000A7050, leaves_glue_copy_20, RET_INT, leaves_writes_ecx_20 },
    { 0x000B7120u, "scaled_tagged_points", sub_000B7120, leaves_glue_scaled_tagged_points, RET_INT, leaves_writes_tagged_points },
    { 0x000B8C70u, "mat3_combine_rows", sub_000B8C70, geometry_glue_mat3_combine_rows, RET_INT, leaves_writes_ecx_16 },
    { 0x000B7690u, "get_vec4_20", sub_000B7690, geometry_glue_get_vec4_20, RET_INT, leaves_writes_arg0_16 },
    { 0x00165710u, "get_vec4_10", sub_00165710, leaves_glue_get_vec4_10, RET_INT, leaves_writes_arg0_16 },
    { 0x000C0A50u, "set_vec4_50", sub_000C0A50, leaves_glue_set_vec4_50, RET_INT, leaves_writes_ecx_50_16 },
    { 0x0009B7A0u, "handle_10_set_2c", sub_0009B7A0, handles_glue_handle_10_set_2c, RET_INT, handles_writes_handle_10_set_2c },
    { 0x000F8DC0u, "dword_stack_top", sub_000F8DC0, arrays_glue_dword_stack_top, RET_INT, leaves_writes_none },
    { 0x00013D30u, "is_one_of_six_ids", sub_00013D30, ids_glue_is_one_of_six_ids, RET_INT, leaves_writes_none },
    { 0x000A7080u, "copy_12", sub_000A7080, leaves_glue_copy_12, RET_INT, leaves_writes_ecx_12b },
    { 0x000B9700u, "le_field_8", sub_000B9700, leaves_glue_le_field_8, RET_INT, leaves_writes_arg0_byte },
    { 0x000B97A0u, "ptr_set_find", sub_000B97A0, arrays_glue_ptr_set_find, RET_INT, leaves_writes_none },
    { 0x000C80F0u, "mat34_transpose3", sub_000C80F0, geometry_glue_mat34_transpose3, RET_INT, geometry_writes_ecx_30 },
    { 0x000F1800u, "phase_flip", sub_000F1800, timing_glue_phase_flip, RET_INT, timing_writes_ecx_30_8 },
    { 0x00122CF0u, "global_2591ac_nonneg", sub_00122CF0, globals_glue_global_2591ac_nonneg, RET_INT, leaves_writes_none },
    { 0x000CCE70u, "dequant_s16x3_at_2", sub_000CCE70, leaves_glue_dequant_s16x3_at_2, RET_INT, leaves_writes_arg0_12 },
    { 0x000CCEC0u, "dequant_s16x3_at_8", sub_000CCEC0, leaves_glue_dequant_s16x3_at_8, RET_INT, leaves_writes_arg0_12 },
    { 0x000D7900u, "mat3_transpose_mul", sub_000D7900, geometry_glue_mat3_transpose_mul, RET_INT, leaves_writes_ecx_12 },
    { 0x000A6F70u, "init_from_278bec", sub_000A6F70, classes_glue_init_from_278bec, RET_INT, leaves_writes_ecx_20 },
    { 0x000C0D40u, "write_transform_record", sub_000C0D40, leaves_glue_write_transform_record, RET_INT, leaves_writes_arg2_80 },
    { 0x00052010u, "is_one_of_two_ids", sub_00052010, ids_glue_is_one_of_two_ids, RET_INT, leaves_writes_none },
    { 0x000514A0u, "is_player_kind", sub_000514A0, ids_glue_is_player_kind, RET_INT, ids_writes_is_player_kind },
    { 0x000B0BF0u, "ramp_28", sub_000B0BF0, timing_glue_ramp_28, RET_INT, timing_writes_ecx_28_4 },
    { 0x000B0D40u, "vec3_lerp", sub_000B0D40, geometry_glue_vec3_lerp, RET_INT, leaves_writes_ecx_12 },
    { 0x0009D4B0u, "set_point_scaled", sub_0009D4B0, leaves_glue_set_point_scaled, RET_INT, leaves_writes_set_point_scaled },
    { 0x0012B840u, "flag_b3_bit1", sub_0012B840, leaves_glue_flag_b3_bit1, RET_INT, leaves_writes_none },
    { 0x0004F4E0u, "is_38082939_or_a75ffaeb", sub_0004F4E0, ids_glue_is_38082939_or_a75ffaeb, RET_INT, leaves_writes_none },
    { 0x0007E450u, "flag_240_as_float", sub_0007E450, leaves_glue_flag_240_as_float, RET_ST0, leaves_writes_none },
    { 0x000F0940u, "apply_update_record", sub_000F0940, leaves_glue_apply_update_record, RET_INT, leaves_writes_apply_update_record },
    { 0x000F3EC0u, "accumulate_858", sub_000F3EC0, timing_glue_accumulate_858, RET_INT, timing_writes_ecx_858_4 },
    { 0x000A7420u, "is_53cdbfe2_or_a75ffaeb", sub_000A7420, ids_glue_is_53cdbfe2_or_a75ffaeb, RET_INT, leaves_writes_none },
    { 0x000621E0u, "is_one_of_four_ids", sub_000621E0, ids_glue_is_one_of_four_ids, RET_INT, leaves_writes_none },
    { 0x000154D0u, "is_one_of_six_ids_b", sub_000154D0, ids_glue_is_one_of_six_ids_b, RET_INT, leaves_writes_none },
    { 0x000AB640u, "set_target_if_weighted", sub_000AB640, leaves_glue_set_target_if_weighted, RET_INT, leaves_writes_ecx_44_13 },
    { 0x0009D6B0u, "any_active", sub_0009D6B0, leaves_glue_any_active, RET_INT, leaves_writes_none },
    { 0x00082560u, "field_30_eq_38", sub_00082560, leaves_glue_field_30_eq_38, RET_INT, leaves_writes_none },
    { 0x000C2580u, "inverse_scale_matrix", sub_000C2580, geometry_glue_inverse_scale_matrix, RET_INT, geometry_writes_arg0_30 },
    { 0x000FF220u, "record_248_set_row_third", sub_000FF220, records_glue_record_248_set_row_third, RET_INT, records_writes_record_248_set_row_third },
    { 0x000FF1E0u, "record_248_set_float", sub_000FF1E0, records_glue_record_248_set_float, RET_INT, records_writes_record_248_set_float },
    { 0x000144C0u, "float_max", sub_000144C0, geometry_glue_float_max, RET_ST0, leaves_writes_none },
    { 0x000606D0u, "copy_3c", sub_000606D0, leaves_glue_copy_3c, RET_INT, leaves_writes_ecx_3c },
    { 0x0004C990u, "not_kind_90_48c1b938", sub_0004C990, ids_glue_not_kind_90_48c1b938, RET_INT, leaves_writes_none },
    { 0x000A4EA0u, "flag_37_or_34", sub_000A4EA0, leaves_glue_flag_37_or_34, RET_INT, leaves_writes_none },
    { 0x000C2820u, "add_vec4_100", sub_000C2820, leaves_glue_add_vec4_100, RET_INT, leaves_writes_ecx_100_16 },
    { 0x0012D8A0u, "field_8_positive", sub_0012D8A0, leaves_glue_field_8_positive, RET_INT, leaves_writes_none },
    { 0x000FF1A0u, "record_248_field_17c", sub_000FF1A0, records_glue_record_248_field_17c, RET_INT, leaves_writes_none },
    { 0x001146D0u, "motor_curves_step", sub_001146D0, records_glue_motor_curves_step, RET_VOID, records_writes_motor_curves_step },
    { 0x000E7080u, "command_push6", sub_000E7080, leaves_glue_command_push6, RET_INT, leaves_writes_command_push6 },
    { 0x00016950u, "rescale_point", sub_00016950, leaves_glue_rescale_point, RET_INT, leaves_writes_rescale_point },
    { 0x000A7460u, "get_point_50_if_84", sub_000A7460, leaves_glue_get_point_50_if_84, RET_INT, leaves_writes_arg0_12 },
    { 0x000E9060u, "phase_flip_450", sub_000E9060, timing_glue_phase_flip_450, RET_INT, timing_writes_ecx_450_1 },
    { 0x001049F0u, "frame_timing_setup", sub_001049F0, timing_glue_frame_timing_setup, RET_INT, timing_writes_frame_timing_setup },
    { 0x00104C00u, "countdown_3040", sub_00104C00, timing_glue_countdown_3040, RET_INT, timing_writes_ecx_303c_8 },
    { 0x00122CE0u, "global_286804_positive", sub_00122CE0, globals_glue_global_286804_positive, RET_INT, leaves_writes_none },
    { 0x000F4810u, "extrapolate_pairs", sub_000F4810, geometry_glue_extrapolate_pairs, RET_INT, geometry_writes_extrapolate_pairs },
    { 0x00022230u, "global_timers_sub", sub_00022230, timing_glue_global_timers_sub, RET_INT, timing_writes_global_timers },
    { 0x00037C60u, "add_float_4", sub_00037C60, leaves_glue_add_float_4, RET_INT, leaves_writes_ecx_4_4 },
    { 0x0007E620u, "flag_130_bit2", sub_0007E620, leaves_glue_flag_130_bit2, RET_INT, leaves_writes_none },
    { 0x0007E650u, "flag_130_bit0", sub_0007E650, leaves_glue_flag_130_bit0, RET_INT, leaves_writes_none },
    { 0x00086D60u, "mark_dirty_tree", sub_00086D60, leaves_glue_mark_dirty_tree, RET_INT, leaves_writes_mark_dirty_tree },
    { 0x0009D320u, "grow_to_limit", sub_0009D320, timing_glue_grow_to_limit, RET_INT, timing_writes_ecx_8_4 },
    { 0x000D3CC0u, "clear_pending_80", sub_000D3CC0, leaves_glue_clear_pending_80, RET_INT, leaves_writes_clear_pending_80 },
    { 0x001115C0u, "as_type_f4934ff7", sub_001115C0, ids_glue_as_type_f4934ff7, RET_INT, leaves_writes_none },
    { 0x0009DDF0u, "list_10_find_3c", sub_0009DDF0, lists_glue_list_10_find_3c, RET_INT, leaves_writes_none },
    { 0x0004C3F0u, "scale_by_kind_10", sub_0004C3F0, leaves_glue_scale_by_kind_10, RET_INT, leaves_writes_scale_by_kind },
    { 0x0004C450u, "scale_by_kind_0c", sub_0004C450, leaves_glue_scale_by_kind_0c, RET_INT, leaves_writes_scale_by_kind },
    { 0x0005A600u, "table_248090_next_float", sub_0005A600, globals_glue_table_248090_next_float, RET_ST0, leaves_writes_none },
    { 0x0006BD30u, "active_object_3c", sub_0006BD30, globals_glue_active_object_3c, RET_INT, leaves_writes_none },
    { 0x000817D0u, "block_130_4c_first", sub_000817D0, leaves_glue_block_130_4c_first, RET_INT, leaves_writes_none },
    { 0x000FF160u, "record_248_float_10", sub_000FF160, records_glue_record_248_float_10, RET_ST0, leaves_writes_none },
    { 0x00012060u, "addr_bc_or_null", sub_00012060, leaves_glue_addr_bc_or_null, RET_INT, leaves_writes_none },
    { 0x0001A840u, "field_20_first", sub_0001A840, leaves_glue_field_20_first, RET_INT, leaves_writes_none },
    { 0x00111460u, "arena_offset", sub_00111460, memory_glue_arena_offset, RET_INT, leaves_writes_none },
    { 0x001114A0u, "arena_ref_init", sub_001114A0, memory_glue_arena_ref_init, RET_INT, memory_writes_arena_ref_init },
    { 0x00111470u, "arena_alloc_a", sub_00111470, memory_glue_arena_alloc_a, RET_INT, memory_writes_arena_alloc_a },
    { 0x001114D0u, "arena_alloc_b", sub_001114D0, memory_glue_arena_alloc_b, RET_INT, leaves_writes_arena_alloc_b },
    { 0x000F8870u, "get_extent", sub_000F8870, geometry_glue_get_extent, RET_INT, geometry_writes_arg0_8 },
    { 0x000F88B0u, "get_extent_78", sub_000F88B0, geometry_glue_get_extent_78, RET_INT, geometry_writes_arg0_8 },
    { 0x000E5A40u, "set_scale_2d", sub_000E5A40, geometry_glue_set_scale_2d, RET_INT, geometry_writes_ecx_20_20 },
    { 0x00110270u, "map_insert", sub_00110270, arrays_glue_map_insert, RET_INT, arrays_writes_map_insert },
    { 0x0010E6A0u, "named_pool_fill", sub_0010E6A0, arrays_glue_named_pool_fill, RET_VOID, arrays_writes_decline },
    { 0x0010E620u, "named_pool_remove", sub_0010E620, arrays_glue_named_pool_remove, RET_AL, arrays_writes_decline },
    { 0x0010E8C0u, "named_pool_destroy", sub_0010E8C0, arrays_glue_named_pool_destroy, RET_VOID, arrays_writes_decline },
    { 0x000DB950u, "in_list4_be8", sub_000DB950, arrays_glue_in_list4_be8, RET_INT, leaves_writes_none },
    { 0x000DB160u, "resource_level_has_block", sub_000DB160, arrays_glue_resource_level_has_block, RET_AL, leaves_writes_none },
    { 0x000B9BC0u, "memcpy_cdecl", sub_000B9BC0, memory_glue_memcpy_cdecl, RET_INT, memory_writes_memcpy_cdecl },
    { 0x000D2A00u, "nonzero_08", sub_000D2A00, leaves_glue_nonzero_08, RET_INT, leaves_writes_none },
    { 0x000D99A0u, "span_take", sub_000D99A0, memory_glue_span_take, RET_INT, leaves_writes_ecx_8_8 },
    { 0x000D81A0u, "global_250a9c_span", sub_000D81A0, globals_glue_global_250a9c_span, RET_INT, leaves_writes_none },
    { 0x00016890u, "set_x_only", sub_00016890, leaves_glue_set_x_only, RET_INT, leaves_writes_ecx_16 },
    { 0x00181250u, "not_next_index", sub_00181250, leaves_glue_not_next_index, RET_INT, leaves_writes_arg0_byte },
    { 0x000667E0u, "is_one_of_three_ids", sub_000667E0, ids_glue_is_one_of_three_ids, RET_INT, leaves_writes_none },
    { 0x000FD780u, "dword_stack_dd0_top", sub_000FD780, arrays_glue_dword_stack_dd0_top, RET_INT, leaves_writes_none },
    { 0x000F7F60u, "thing56_array_make", sub_000F7F60, memory_glue_thing56_array_make, RET_VOID, memory_writes_thing56_array_make },
    { 0x000F8110u, "bitstream_read", sub_000F8110, memory_glue_bitstream_read, RET_INT, memory_writes_ecx_5 },
    { 0x000DA4D0u, "heap_alloc", sub_000DA4D0, memory_glue_heap_alloc, RET_INT, memory_writes_heap_alloc },
    { 0x000DA760u, "heap_free", sub_000DA760, memory_glue_heap_free, RET_INT, memory_writes_heap_free },
    { 0x0006B710u, "heap_dealloc", sub_0006B710, memory_glue_heap_dealloc, RET_INT, memory_writes_heap_dealloc },
    { 0x0006C820u, "holder_ring_free_blocks", sub_0006C820, memory_glue_holder_ring_free_blocks, RET_VOID, memory_writes_holder_ring_free_blocks },
    { 0x0006C800u, "holder_ring_clear", sub_0006C800, memory_glue_holder_ring_clear, RET_VOID, memory_writes_holder_ring_clear },
    { 0x0006C870u, "object_holder_ring_clear", sub_0006C870, memory_glue_object_holder_ring_clear, RET_VOID, memory_writes_decline },
    { 0x00101950u, "global_object_ring_empty", sub_00101950, memory_glue_global_object_ring_empty, RET_VOID, memory_writes_decline },
    { 0x001053E0u, "pooled_object_ring_empty", sub_001053E0, memory_glue_pooled_object_ring_empty, RET_VOID, memory_writes_decline },
    { 0x00064210u, "holder_ring_delete_objects", sub_00064210, memory_glue_holder_ring_delete_objects, RET_VOID, objects_writes_decline },
    { 0x0006C890u, "holder_ring_delete_missions", sub_0006C890, memory_glue_holder_ring_delete_missions, RET_VOID, objects_writes_decline },
    { 0x000D97F0u, "heap_alloc_or_grow", sub_000D97F0, memory_glue_heap_alloc_or_grow, RET_INT, memory_writes_heap_alloc_or_grow },
    { 0x000D98A0u, "heap_construct_with_region", sub_000D98A0, memory_glue_heap_construct_with_region, RET_INT, memory_writes_heap_construct_with_region },
    { 0x0006B6F0u, "heap_alloc_16", sub_0006B6F0, memory_glue_heap_alloc_16, RET_INT, memory_writes_heap_alloc_16 },
    { 0x0006B6D0u, "allocate_aligned", sub_0006B6D0, memory_glue_allocate_aligned, RET_INT, memory_writes_allocate_aligned },
    { 0x0005C750u, "vector_with_resource_init", sub_0005C750, memory_glue_vector_with_resource_init, RET_INT, memory_writes_vector_with_resource_init },
    { 0x00066060u, "hash_table_init_three_words", sub_00066060, memory_glue_hash_table_init_three_words, RET_INT, memory_writes_hash_table_init_three_words },
    { 0x0006DBA0u, "marked_things_create", sub_0006DBA0, memory_glue_marked_things_create, RET_VOID, memory_writes_marked_things_create },
    { 0x00066B50u, "timed_nodes_step", sub_00066B50, memory_glue_timed_nodes_step, RET_VOID, objects_writes_decline },
    { 0x00066AA0u, "lasting_nodes_step", sub_00066AA0, memory_glue_lasting_nodes_step, RET_VOID, objects_writes_decline },
    { 0x00066C50u, "timed_node_lists_init", sub_00066C50, memory_glue_timed_node_lists_init, RET_INT, memory_writes_timed_node_lists_init },
    { 0x0006A090u, "script_functions_init", sub_0006A090, memory_glue_script_functions_init, RET_INT, memory_writes_script_functions_init },
    { 0x00066290u, "pair_table_object_init", sub_00066290, memory_glue_pair_table_object_init, RET_INT, memory_writes_pair_table_object_init },
    { 0x0005ACF0u, "hash_table_init_five_words", sub_0005ACF0, memory_glue_hash_table_init_five_words, RET_INT, memory_writes_hash_table_init_five_words },
    { 0x000308C0u, "lua_reference_set_construct", sub_000308C0, memory_glue_lua_reference_set_construct, RET_INT, memory_writes_lua_reference_set_construct },
    { 0x000B9F30u, "vector_reserve", sub_000B9F30, memory_glue_vector_reserve, RET_INT, memory_writes_vector_reserve },
    { 0x000B9FA0u, "vector_reserve_double", sub_000B9FA0, memory_glue_vector_reserve_double, RET_INT, memory_writes_vector_reserve_double },
    { 0x000B9460u, "class_members_of_type_13", sub_000B9460, memory_glue_class_members_of_type_13, RET_INT, objects_writes_decline },
    { 0x000B93D0u, "class_members_of_type_12", sub_000B93D0, memory_glue_class_members_of_type_12, RET_INT, objects_writes_decline },
    { 0x000B8420u, "class_230e90_new", sub_000B8420, memory_glue_class_230e90_new, RET_INT, memory_writes_class_230e90_new },
    { 0x000B9990u, "probe_table8_destroy", sub_000B9990, memory_glue_probe_table8_destroy, RET_VOID, memory_writes_probe_table8_destroy },
    { 0x000B9950u, "probe_table8_construct", sub_000B9950, memory_glue_probe_table8_construct, RET_INT, memory_writes_probe_table8_construct },
    { 0x00093190u, "animated_state_construct", sub_00093190, memory_glue_animated_state_construct, RET_INT, memory_writes_animated_state_construct },
    { 0x000954F0u, "key_table8_construct", sub_000954F0, memory_glue_key_table8_construct, RET_INT, memory_writes_key_table8_construct },
    { 0x001103B0u, "live_object_table_construct", sub_001103B0, memory_glue_live_object_table_construct, RET_INT, memory_writes_live_object_table_construct },
    { 0x001103F0u, "live_object_table_destroy", sub_001103F0, memory_glue_live_object_table_destroy, RET_VOID, memory_writes_live_object_table_destroy },
    { 0x00113930u, "counting_table_construct", sub_00113930, memory_glue_counting_table_construct, RET_INT, memory_writes_counting_table_construct },
    { 0x00113A30u, "two_key_tables_construct", sub_00113A30, memory_glue_two_key_tables_construct, RET_INT, memory_writes_two_key_tables_construct },
    { 0x00113A50u, "two_key_tables_destroy", sub_00113A50, memory_glue_two_key_tables_destroy, RET_VOID, memory_writes_two_key_tables_destroy },
    { 0x00113A70u, "words_and_table_construct", sub_00113A70, memory_glue_words_and_table_construct, RET_INT, memory_writes_words_and_table_construct },
    { 0x00113AA0u, "words_and_table_destroy", sub_00113AA0, memory_glue_words_and_table_destroy, RET_VOID, memory_writes_words_and_table_destroy },
    { 0x00115F60u, "record_tables_open", sub_00115F60, memory_glue_record_tables_open, RET_VOID, memory_writes_record_tables_open },
    { 0x00110030u, "vector48_destroy", sub_00110030, memory_glue_vector48_destroy, RET_VOID, memory_writes_vector48_destroy },
    { 0x0010FED0u, "vector48_insert", sub_0010FED0, memory_glue_vector48_insert, RET_INT, memory_writes_vector48_insert },
    { 0x0010FF70u, "track_vector48_construct", sub_0010FF70, memory_glue_track_vector48_construct, RET_INT, memory_writes_decline },
    { 0x00110800u, "texture_animation_delete", sub_00110800, memory_glue_texture_animation_delete, RET_INT, memory_writes_decline },
    { 0x00111AB0u, "probe_delete", sub_00111AB0, memory_glue_probe_delete, RET_INT, memory_writes_decline },
    { 0x00090A30u, "key_table16_construct", sub_00090A30, memory_glue_key_table16_construct, RET_INT, memory_writes_key_table16_construct },
    { 0x000A71F0u, "aim_holder_construct", sub_000A71F0, memory_glue_aim_holder_construct, RET_INT, memory_writes_aim_holder_construct },
    { 0x000BC370u, "vector_push", sub_000BC370, memory_glue_vector_push, RET_INT, memory_writes_vector_push },
    { 0x00181520u, "vector_manager_alloc", sub_00181520, memory_glue_vector_manager_alloc, RET_INT, memory_writes_vector_manager_alloc },
    { 0x000DA8B0u, "heap_alloc_fixed", sub_000DA8B0, memory_glue_heap_alloc_fixed, RET_INT, memory_writes_heap_alloc_fixed },
    { 0x00038120u, "dword_vector_init", sub_00038120, memory_glue_dword_vector_init, RET_INT, memory_writes_dword_vector_init },
    { 0x00095220u, "triple_vector_init", sub_00095220, memory_glue_triple_vector_init, RET_INT, memory_writes_triple_vector_init },
    { 0x0005A200u, "record_table_init", sub_0005A200, memory_glue_record_table_init, RET_INT, memory_writes_record_table_init },
    { 0x00039020u, "keyed_dword_vector_init", sub_00039020, memory_glue_keyed_dword_vector_init, RET_INT, memory_writes_keyed_dword_vector_init },
    { 0x00012360u, "vector_of_counted_words", sub_00012360, memory_glue_vector_of_counted_words, RET_INT, objects_writes_decline },
    { 0x00037340u, "seeded_vector_construct", sub_00037340, memory_glue_seeded_vector_construct, RET_INT, memory_writes_seeded_vector_construct },
    { 0x00039180u, "keyed_tables_find", sub_00039180, memory_glue_keyed_tables_find, RET_INT, memory_writes_keyed_tables_find },
    { 0x000392D0u, "keyed_entries_look_up", sub_000392D0, memory_glue_keyed_entries_look_up, RET_VOID, objects_writes_decline },
    { 0x000896C0u, "class_22e94c_init", sub_000896C0, memory_glue_class_22e94c_init, RET_INT, memory_writes_class_22e94c_init },
    { 0x0008DBB0u, "class_22eddc_init", sub_0008DBB0, memory_glue_class_22eddc_init, RET_INT, memory_writes_class_22eddc_init },
    { 0x00092060u, "spawn_keeper_destroy", sub_00092060, memory_glue_spawn_keeper_destroy, RET_VOID, memory_writes_decline },
    { 0x00092000u, "spawn_keeper_construct", sub_00092000, memory_glue_spawn_keeper_construct, RET_INT, memory_writes_decline },
    { 0x00097140u, "triple_vector_pair_create", sub_00097140, memory_glue_triple_vector_pair_create, RET_INT, memory_writes_triple_vector_pair_create },
    { 0x000971A0u, "triple_vector_pair_destroy", sub_000971A0, memory_glue_triple_vector_pair_destroy, RET_VOID, memory_writes_triple_vector_pair_destroy },
    { 0x000918D0u, "start_up_tables_destroy", sub_000918D0, memory_glue_start_up_tables_destroy, RET_VOID, objects_writes_decline },
    { 0x00091870u, "start_up_tables_construct", sub_00091870, memory_glue_start_up_tables_construct, RET_INT, memory_writes_start_up_tables_construct },
    { 0x00096130u, "record_keeper_construct", sub_00096130, memory_glue_record_keeper_construct, RET_INT, memory_writes_record_keeper_construct },
    { 0x00096660u, "record_keeper_destruct", sub_00096660, memory_glue_record_keeper_destruct, RET_VOID, memory_writes_decline },
    { 0x00096400u, "record_keeper_hand_out", sub_00096400, memory_glue_record_keeper_hand_out, RET_VOID, memory_writes_decline },
    { 0x00097570u, "triple_vector_pair_release", sub_00097570, memory_glue_triple_vector_pair_release, RET_VOID, memory_writes_triple_vector_pair_release },
    { 0x000E4770u, "vector_table_init", sub_000E4770, memory_glue_vector_table_init, RET_INT, memory_writes_vector_table_init },
    { 0x00108F20u, "object_108f20_init", sub_00108F20, memory_glue_object_108f20_init, RET_INT, memory_writes_object_108f20_init },
    { 0x0001EB70u, "class_227378_init", sub_0001EB70, memory_glue_class_227378_init, RET_INT, memory_writes_class_227378_init },
    { 0x000C70B0u, "one_list_append", sub_000C70B0, memory_glue_one_list_append, RET_INT, memory_writes_one_list_append },
    { 0x000C7020u, "words_48_remove", sub_000C7020, memory_glue_words_48_remove, RET_VOID, memory_writes_words_48_remove },
    { 0x000C7070u, "words_48_append", sub_000C7070, memory_glue_words_48_append, RET_VOID, memory_writes_words_48_append },
    { 0x000BB160u, "fourth_list_append", sub_000BB160, memory_glue_fourth_list_append, RET_INT, memory_writes_fourth_list_append },
    { 0x000BB1A0u, "third_list_append", sub_000BB1A0, memory_glue_third_list_append, RET_INT, memory_writes_third_list_append },
    { 0x000BBB70u, "third_list_close_up", sub_000BBB70, memory_glue_third_list_close_up, RET_VOID, memory_writes_third_list_close_up },
    { 0x000BBC50u, "three_lists_close_up", sub_000BBC50, memory_glue_three_lists_close_up, RET_VOID, memory_writes_three_lists_close_up },
    { 0x000B8F90u, "place_table_object_construct", sub_000B8F90, memory_glue_place_table_object_construct, RET_INT, memory_writes_place_table_object_construct },
    { 0x000BB1E0u, "second_list_append", sub_000BB1E0, memory_glue_second_list_append, RET_INT, memory_writes_second_list_append },
    { 0x000BB220u, "first_list_append", sub_000BB220, memory_glue_first_list_append, RET_INT, memory_writes_first_list_append },
    { 0x000BB260u, "word_vector_destroy", sub_000BB260, memory_glue_word_vector_destroy, RET_VOID, memory_writes_word_vector_destroy },
    { 0x00132310u, "entity_holder_take_listener", sub_00132310, memory_glue_entity_holder_take_listener, RET_VOID, memory_writes_entity_holder_take_listener },
    { 0x000C35C0u, "keyed_pairs_add", sub_000C35C0, memory_glue_keyed_pairs_add, RET_VOID, memory_writes_keyed_pairs_add },
    { 0x00122C70u, "film_memory_take", sub_00122C70, memory_glue_film_memory_take, RET_INT, memory_writes_film_memory_take },
    { 0x00122C90u, "film_memory_give_back", sub_00122C90, memory_glue_film_memory_give_back, RET_INT, memory_writes_film_memory_give_back },
    { 0x001247E0u, "stand_in_make_body", sub_001247E0, memory_glue_stand_in_make_body, RET_VOID, memory_writes_stand_in_make_body },
    { 0x001256F0u, "ragdoll_keeper_resize", sub_001256F0, memory_glue_ragdoll_keeper_resize, RET_VOID, memory_writes_decline },
    { 0x00125800u, "ragdoll_keeper_resize_generic", sub_00125800, memory_glue_ragdoll_keeper_resize_generic, RET_VOID, memory_writes_decline },
    { 0x00125460u, "ragdoll_keeper_find", sub_00125460, memory_glue_ragdoll_keeper_find, RET_INT, small_writes_none },
    { 0x001254C0u, "ragdoll_keeper_find_generic", sub_001254C0, memory_glue_ragdoll_keeper_find_generic, RET_INT, small_writes_none },
    { 0x00125640u, "ragdoll_list_find", sub_00125640, memory_glue_ragdoll_list_find, RET_INT, memory_writes_ragdoll_list_find },
    { 0x00125680u, "ragdoll_list_has", sub_00125680, memory_glue_ragdoll_list_has, RET_INT, small_writes_none },
    { 0x001256C0u, "ragdoll_list_erase_at", sub_001256C0, memory_glue_ragdoll_list_erase_at, RET_INT, memory_writes_ragdoll_list_erase_at },
    { 0x00125A70u, "ragdoll_keeper_destroy", sub_00125A70, memory_glue_ragdoll_keeper_destroy, RET_VOID, memory_writes_decline },
    { 0x00125C10u, "ragdoll_keeper_take_back", sub_00125C10, ragdoll_glue_keeper_take_back, RET_VOID, ragdoll_writes_decline },
    { 0x00125C70u, "ragdoll_keeper_construct", sub_00125C70, memory_glue_ragdoll_keeper_construct, RET_INT, memory_writes_decline },
    { 0x00011D50u, "four_arrays_delete", sub_00011D50, memory_glue_four_arrays_delete, RET_INT, memory_writes_decline },
    { 0x00036710u, "flagged_twenty_insert", sub_00036710, memory_glue_flagged_twenty_insert, RET_INT, memory_writes_decline },
    { 0x00038E80u, "keyed_five_insert", sub_00038E80, memory_glue_keyed_five_insert, RET_INT, memory_writes_decline },
    { 0x00038F00u, "keyed_pair_insert", sub_00038F00, memory_glue_keyed_pair_insert, RET_INT, memory_writes_decline },
    { 0x00038F60u, "keyed_word_insert", sub_00038F60, memory_glue_keyed_word_insert, RET_INT, memory_writes_decline },
    { 0x000398E0u, "keyed_lists_gap", sub_000398E0, memory_glue_keyed_lists_gap, RET_VOID, memory_writes_decline },
    { 0x00125CD0u, "ragdoll_keeper_delete_self", sub_00125CD0, memory_glue_ragdoll_keeper_delete, RET_INT, memory_writes_decline },
    { 0x001258C0u, "keeper_let_ragdoll_go", sub_001258C0, memory_glue_keeper_let_ragdoll_go, RET_VOID, memory_writes_decline },
    { 0x0006C790u, "two_rings_destroy", sub_0006C790, memory_glue_two_rings_destroy, RET_VOID, memory_writes_decline },
    { 0x00067150u, "drawn_lists_add_thing", sub_00067150, memory_glue_drawn_lists_add_thing, RET_VOID, memory_writes_decline },
    { 0x00039BA0u, "keyed_list_put", sub_00039BA0, memory_glue_keyed_list_put, RET_VOID, memory_writes_decline },
    { 0x0012A640u, "owned_vector_append_at", sub_0012A640, memory_glue_owned_vector_append_at, RET_INT, memory_writes_vector_append_at },
    { 0x0012AD60u, "body_attribute_set", sub_0012AD60, memory_glue_body_attribute_set, RET_VOID, memory_writes_body_attribute_set },
    { 0x0012D2B0u, "limb_set_listener", sub_0012D2B0, memory_glue_limb_set_listener, RET_VOID, memory_writes_limb_set_listener },
    { 0x00134FE0u, "corner_body_add", sub_00134FE0, memory_glue_corner_body_add, RET_VOID, memory_writes_corner_body_add },
    { 0x000C3550u, "keyed_pairs_copy", sub_000C3550, memory_glue_keyed_pairs_copy, RET_VOID, memory_writes_keyed_pairs_copy },
    { 0x000C3620u, "world_thing_construct", sub_000C3620, memory_glue_world_thing_construct, RET_VOID, memory_writes_world_thing_construct },
    { 0x000C01A0u, "pair_description_destroy", sub_000C01A0, memory_glue_pair_description_destroy, RET_INT, memory_writes_pair_description_destroy },
    { 0x000C4640u, "body_group_add", sub_000C4640, memory_glue_body_group_add, RET_VOID, memory_writes_body_group_add },
    { 0x000C3A30u, "body_group_remove", sub_000C3A30, memory_glue_body_group_remove, RET_VOID, memory_writes_body_group_remove },
    { 0x000BB350u, "rigid_body_construct", sub_000BB350, memory_glue_rigid_body_construct, RET_INT, memory_writes_rigid_body_construct },
    { 0x000C4600u, "island_pair_wait", sub_000C4600, memory_glue_island_pair_wait, RET_VOID, memory_writes_island_pair_wait },
    { 0x000C4710u, "island_action_add", sub_000C4710, memory_glue_island_action_add, RET_VOID, memory_writes_island_action_add },
    { 0x000C46A0u, "island_constraint_add", sub_000C46A0, memory_glue_island_constraint_add, RET_VOID, memory_writes_island_constraint_add },
    { 0x000C4BE0u, "island_destroy", sub_000C4BE0, memory_glue_island_destroy, RET_VOID, memory_writes_island_destroy },
    { 0x000C5780u, "island_delete", sub_000C5780, memory_glue_island_delete, RET_INT, memory_writes_decline_island_delete },
    { 0x000B8FE0u, "block_table_object_delete", sub_000B8FE0, memory_glue_block_table_object_delete, RET_INT, memory_writes_decline },
    { 0x000C7DE0u, "constraint_set_first_body", sub_000C7DE0, memory_glue_constraint_set_first_body, RET_VOID, memory_writes_constraint_set_first_body },
    { 0x000C7E30u, "constraint_set_second_body", sub_000C7E30, memory_glue_constraint_set_second_body, RET_VOID, memory_writes_constraint_set_second_body },
    { 0x000C7E90u, "constraint_construct", sub_000C7E90, memory_glue_constraint_construct, RET_VOID, memory_writes_constraint_construct },
    { 0x000C7A00u, "byte_list_put", sub_000C7A00, memory_glue_byte_list_put, RET_INT, memory_writes_byte_list_put },
    { 0x000C0E90u, "motion_delete", sub_000C0E90, memory_glue_motion_delete, RET_INT, memory_writes_physics_object_delete },
    { 0x000C22C0u, "motion_231c88_delete", sub_000C22C0, memory_glue_motion_231c88_delete, RET_INT, memory_writes_physics_object_delete },
    { 0x000C6B00u, "contact_handler_delete", sub_000C6B00, memory_glue_contact_handler_delete, RET_INT, memory_writes_physics_object_delete },
    { 0x000C13F0u, "engine_object_destroy", sub_000C13F0, memory_glue_engine_object_destroy, RET_VOID, memory_writes_engine_object_destroy },
    { 0x000BBEF0u, "world_body_find_group", sub_000BBEF0, memory_glue_world_body_find_group, RET_VOID, objects_writes_decline },
    { 0x000BC730u, "world_join_add", sub_000BC730, memory_glue_world_join_add, RET_VOID, memory_writes_world_join_add },
    { 0x000BC2F0u, "world_group_wake", sub_000BC2F0, memory_glue_world_group_wake, RET_VOID, objects_writes_decline },
    { 0x000BC280u, "world_group_sleep", sub_000BC280, memory_glue_world_group_sleep, RET_VOID, objects_writes_decline },
    { 0x000C13C0u, "placement_cache_delete", sub_000C13C0, memory_glue_placement_cache_delete, RET_INT, memory_writes_placement_cache_delete },
    { 0x000BB0A0u, "search_clear_forward", sub_000BB0A0, memory_glue_search_clear_forward, RET_INT, memory_writes_search_clear_forward },
    { 0x000BB050u, "search_clear_mid", sub_000BB050, memory_glue_search_clear_88, RET_INT, memory_writes_search_clear_88 },
    { 0x000BB000u, "search_clear_high", sub_000BB000, memory_glue_search_clear_94, RET_INT, memory_writes_search_clear_94 },
    { 0x00097600u, "vector_ensure_capacity", sub_00097600, memory_glue_vector_ensure_capacity, RET_INT, memory_writes_vector_ensure_capacity },
    { 0x00063B40u, "triple_vector_ensure_capacity", sub_00063B40, memory_glue_triple_vector_ensure_capacity, RET_VOID, memory_writes_triple_vector_ensure_capacity },
    { 0x00064270u, "triple_vector_open_gap", sub_00064270, memory_glue_triple_vector_open_gap, RET_VOID, memory_writes_triple_vector_open_gap },
    { 0x00065630u, "group_world_use", sub_00065630, memory_glue_group_world_use, RET_AL, memory_writes_group_world_use },
    { 0x00064F70u, "triple_vector_insert", sub_00064F70, memory_glue_triple_vector_insert, RET_INT, memory_writes_triple_vector_insert },
    { 0x000D8970u, "quad_vector_open_gap", sub_000D8970, memory_glue_quad_vector_open_gap, RET_VOID, memory_writes_quad_vector_open_gap },
    { 0x000924D0u, "sized_triples_open_gap", sub_000924D0, memory_glue_sized_triples_open_gap, RET_VOID, memory_writes_sized_triples_open_gap },
    { 0x000D9060u, "curve_table_prepare", sub_000D9060, memory_glue_curve_table_prepare, RET_VOID, lod_writes_decline },
    { 0x000CB8E0u, "vector8_ensure_capacity", sub_000CB8E0, memory_glue_vector8_ensure_capacity, RET_VOID, memory_writes_vector8_ensure_capacity },
    { 0x0009DD20u, "message_queue_ensure_capacity", sub_0009DD20, memory_glue_message_queue_ensure_capacity, RET_VOID, memory_writes_message_queue_ensure_capacity },
    { 0x000CBA30u, "vector2_ensure_capacity", sub_000CBA30, memory_glue_vector2_ensure_capacity, RET_VOID, memory_writes_vector2_ensure_capacity },
    { 0x000CB970u, "vector18_ensure_capacity", sub_000CB970, memory_glue_vector18_ensure_capacity, RET_VOID, memory_writes_vector18_ensure_capacity },
    { 0x0010F5A0u, "vector48_ensure_capacity", sub_0010F5A0, memory_glue_vector48_ensure_capacity, RET_VOID, memory_writes_vector48_ensure_capacity },
    { 0x000F0AA0u, "chain_records_drop", sub_000F0AA0, memory_glue_chain_records_drop, RET_VOID, memory_writes_chain_records_drop },
    { 0x000CBDC0u, "vector8_gap_open", sub_000CBDC0, memory_glue_vector8_gap_open, RET_VOID, memory_writes_vector8_gap_open },
    { 0x000CBE80u, "vector18_gap_open", sub_000CBE80, memory_glue_vector18_gap_open, RET_VOID, memory_writes_vector18_gap_open },
    { 0x0010F960u, "vector48_gap_open", sub_0010F960, memory_glue_vector48_gap_open, RET_VOID, memory_writes_vector48_gap_open },
    { 0x000CBFB0u, "vector2_gap_open", sub_000CBFB0, memory_glue_vector2_gap_open, RET_VOID, memory_writes_vector2_gap_open },
    { 0x000CC180u, "sampler_block_resize", sub_000CC180, memory_glue_sampler_block_resize, RET_VOID, memory_writes_decline_sampler_block_resize },
    { 0x000E46F0u, "owned_vector_ensure_capacity", sub_000E46F0, memory_glue_owned_vector_ensure_capacity, RET_INT, memory_writes_owned_vector_ensure_capacity },
    { 0x0005C370u, "vector_shift_insert", sub_0005C370, memory_glue_vector_shift_insert, RET_INT, memory_writes_vector_shift_insert },
    { 0x000361D0u, "flagged_vector20_ensure", sub_000361D0, memory_glue_flagged_vector20_ensure, RET_VOID, memory_writes_flagged_vector20_ensure },
    { 0x000382E0u, "keyed_five_vector_ensure", sub_000382E0, memory_glue_keyed_five_vector_ensure, RET_VOID, memory_writes_keyed_five_vector_ensure },
    { 0x000383C0u, "keyed_pair_vector_ensure", sub_000383C0, memory_glue_keyed_pair_vector_ensure, RET_VOID, memory_writes_keyed_pair_vector_ensure },
    { 0x00038490u, "keyed_word_vector_ensure", sub_00038490, memory_glue_keyed_word_vector_ensure, RET_VOID, memory_writes_keyed_word_vector_ensure },
    { 0x00036490u, "flagged_vector20_open_gap", sub_00036490, memory_glue_flagged_vector20_open_gap, RET_VOID, memory_writes_flagged_vector20_open_gap },
    { 0x00038A70u, "keyed_five_vector_open_gap", sub_00038A70, memory_glue_keyed_five_vector_open_gap, RET_VOID, memory_writes_keyed_five_vector_open_gap },
    { 0x00038BF0u, "keyed_pair_vector_open_gap", sub_00038BF0, memory_glue_keyed_pair_vector_open_gap, RET_VOID, memory_writes_keyed_pair_vector_open_gap },
    { 0x00038D30u, "keyed_word_vector_open_gap", sub_00038D30, memory_glue_keyed_word_vector_open_gap, RET_VOID, memory_writes_keyed_word_vector_open_gap },
    { 0x000393D0u, "keyed_vector_vector_ensure", sub_000393D0, memory_glue_keyed_vector_vector_ensure, RET_VOID, objects_writes_decline },
    { 0x00129840u, "owned_vector_open_gap", sub_00129840, memory_glue_owned_vector_open_gap, RET_VOID, memory_writes_owned_vector_open_gap },
    { 0x000E48B0u, "object_doom", sub_000E48B0, memory_glue_object_doom, RET_VOID, memory_writes_object_doom },
    { 0x00095D50u, "word_vector_insert_run", sub_00095D50, memory_glue_word_vector_insert_run, RET_INT, objects_writes_decline },
    { 0x00049F60u, "vector_9c_append", sub_00049F60, memory_glue_vector_9c_append, RET_INT, memory_writes_vector_9c_append },
    { 0x00089640u, "vector_04_append", sub_00089640, memory_glue_vector_04_append, RET_INT, memory_writes_vector_04_append },
    { 0x00095DC0u, "vector_append_at", sub_00095DC0, memory_glue_vector_append_at, RET_INT, memory_writes_vector_append_at },
    { 0x0008DB30u, "group_member_add", sub_0008DB30, memory_glue_group_member_add, RET_VOID, objects_writes_decline },
    { 0x00095EE0u, "record_keeper_add", sub_00095EE0, memory_glue_record_keeper_add, RET_VOID, objects_writes_decline },
    { 0x0009E360u, "message_vector_insert", sub_0009E360, memory_glue_message_vector_insert, RET_INT, memory_writes_decline },
    { 0x0002FDD0u, "vector_append_from", sub_0002FDD0, memory_glue_vector_append_from, RET_INT, memory_writes_vector_append_at },
    { 0x00038A20u, "vector_insert_at", sub_00038A20, memory_glue_vector_insert_at, RET_INT, memory_writes_vector_insert_at },
    { 0x0003A8C0u, "vector_append_by_insert", sub_0003A8C0, memory_glue_vector_append_by_insert, RET_INT, memory_writes_vector_append_at },
    { 0x0006EA40u, "vector_insert_range", sub_0006EA40, memory_glue_vector_insert_range, RET_INT, memory_writes_vector_insert_range },
    { 0x00095F50u, "word_vector_construct_copy", sub_00095F50, memory_glue_word_vector_construct_copy, RET_INT, memory_writes_word_vector_construct_copy },
    { 0x000F8B50u, "node_run_release", sub_000F8B50, memory_glue_node_run_release, RET_INT, memory_writes_node_run_release },
    { 0x0002EB60u, "node_run_release_c", sub_0002EB60, memory_glue_node_run_release_c, RET_INT, memory_writes_node_run_release_c },
    { 0x000B8080u, "zero16_arg1", sub_000B8080, leaves_glue_zero16_arg1, RET_INT, leaves_writes_arg1_16b },
    { 0x000B80A0u, "zero_vectors", sub_000B80A0, leaves_glue_zero_vectors, RET_INT, leaves_writes_zero_vectors },
    { 0x000B80D0u, "zero16", sub_000B80D0, leaves_glue_zero16, RET_INT, leaves_writes_arg0_16b },
    { 0x000DE520u, "node_activate", sub_000DE520, leaves_glue_node_activate, RET_INT, leaves_writes_node_activate },
    { 0x000CB880u, "u16_array_erase", sub_000CB880, arrays_glue_u16_array_erase, RET_INT, arrays_writes_u16_array_erase },
    { 0x000CB7D0u, "record18_erase", sub_000CB7D0, arrays_glue_record18_erase, RET_INT, arrays_writes_record18_erase },
    { 0x00021490u, "flag_4c_if_zero", sub_00021490, leaves_glue_flag_4c_if_zero, RET_INT, leaves_writes_ecx_4c_4 },
    { 0x00113FA0u, "classify_id", sub_00113FA0, ids_glue_classify_id, RET_INT, leaves_writes_none },
    { 0x00171F20u, "reset_record_flags", sub_00171F20, leaves_glue_reset_record_flags, RET_INT, leaves_writes_reset_record_flags },
    { 0x00121100u, "class_236ecc_reset", sub_00121100, classes_glue_class_236ecc_reset, RET_INT, classes_writes_ecx_vtable },
    { 0x000DA9E0u, "construct_2339f8", sub_000DA9E0, classes_glue_construct_2339f8, RET_INT, classes_writes_ecx_vtable },
    { 0x0011CDD0u, "place_list_items", sub_0011CDD0, geometry_glue_place_list_items, RET_INT, geometry_writes_place_list_items },
    { 0x0011A9A0u, "placement_group_move", sub_0011A9A0, geometry_glue_placement_group_move, RET_INT, geometry_writes_placement_group_move },
    { 0x000F2630u, "copy_construct_234e24", sub_000F2630, classes_glue_copy_construct_234e24, RET_INT, classes_writes_ecx_3d },
    { 0x000E2470u, "construct_234308", sub_000E2470, classes_glue_construct_234308, RET_INT, classes_writes_ecx_e4 },
    { 0x000E23C0u, "construct_234308_copy", sub_000E23C0, classes_glue_construct_234308_copy, RET_INT, classes_writes_construct_234308_copy },
    { 0x000E8520u, "swaying_plants_load", sub_000E8520, classes_glue_swaying_plants_load, RET_VOID, classes_writes_decline },
    { 0x000E79D0u, "one_state_model_destroy", sub_000E79D0, classes_glue_one_state_model_destroy, RET_VOID, classes_writes_decline },
    { 0x000E7990u, "one_state_model_load", sub_000E7990, classes_glue_one_state_model_load, RET_VOID, classes_writes_decline },
    { 0x000E4F00u, "lamp_model_load", sub_000E4F00, classes_glue_lamp_model_load, RET_VOID, classes_writes_decline },
    { 0x000E4DB0u, "ten_word_model_load", sub_000E4DB0, classes_glue_ten_word_model_load, RET_VOID, classes_writes_decline },
    { 0x000E1B50u, "skin_pose_part_state", sub_000E1B50, classes_glue_skin_pose_part_state, RET_INT, classes_writes_decline },
    { 0x000E19C0u, "skin_pose_destroy", sub_000E19C0, classes_glue_skin_pose_destroy, RET_VOID, classes_writes_decline },
    { 0x000E1BD0u, "skin_pose_change_states", sub_000E1BD0, classes_glue_skin_pose_change_states, RET_VOID, classes_writes_decline },
    { 0x000E1FC0u, "skin_pose_load", sub_000E1FC0, classes_glue_skin_pose_load, RET_VOID, classes_writes_decline },
    { 0x000E1C60u, "skin_pose_construct_copy", sub_000E1C60, classes_glue_skin_pose_construct_copy, RET_INT, classes_writes_decline },
    { 0x000E6930u, "parts_state_destroy", sub_000E6930, classes_glue_parts_state_destroy, RET_VOID, classes_writes_decline },
    { 0x000E6990u, "parts_state_load", sub_000E6990, classes_glue_parts_state_load, RET_VOID, classes_writes_decline },
    { 0x000E68B0u, "parts_state_construct_copy", sub_000E68B0, classes_glue_parts_state_construct_copy, RET_INT, classes_writes_decline },
    { 0x000F25F0u, "construct_234e24", sub_000F25F0, classes_glue_construct_234e24, RET_INT, classes_writes_ecx_3d },
    { 0x000E7CF0u, "entry_chain_construct", sub_000E7CF0, classes_glue_entry_chain_construct, RET_INT, classes_writes_entry_chain_construct },
    { 0x000E0090u, "drawn_state_make", sub_000E0090, classes_glue_drawn_state_make, RET_INT, classes_writes_drawn_state_make },
    { 0x000E00B0u, "parted_mesh_make", sub_000E00B0, classes_glue_parted_mesh_make, RET_INT, classes_writes_parted_mesh_make },
    { 0x000E3300u, "class_234770_make", sub_000E3300, classes_glue_class_234770_make, RET_INT, classes_writes_class_234770_make },
    { 0x000E5600u, "class_234770_destroy", sub_000E5600, classes_glue_class_234770_destroy, RET_VOID, classes_writes_class_234770_destroy },
    { 0x000E00D0u, "sky_make", sub_000E00D0, classes_glue_sky_make, RET_INT, classes_writes_sky_make },
    { 0x000E00F0u, "skin_state_make", sub_000E00F0, classes_glue_skin_state_make, RET_INT, classes_writes_skin_state_make },
    { 0x000E95B0u, "lamp_make", sub_000E95B0, classes_glue_lamp_make, RET_INT, classes_writes_lamp_make },
    { 0x000E9530u, "angle_parameters_make", sub_000E9530, classes_glue_angle_parameters_make, RET_INT, classes_writes_angle_parameters_make },
    { 0x000E9550u, "kind8_parameters_make", sub_000E9550, classes_glue_kind8_parameters_make, RET_INT, classes_writes_kind8_parameters_make },
    { 0x000E9590u, "ten_parameters_make", sub_000E9590, classes_glue_ten_parameters_make, RET_INT, classes_writes_ten_parameters_make },
    { 0x000E01E0u, "grid_surface_make", sub_000E01E0, classes_glue_grid_surface_make, RET_INT, classes_writes_decline },
    { 0x000E7DA0u, "grid_surface_load", sub_000E7DA0, classes_glue_grid_surface_load, RET_VOID, classes_writes_decline },
    { 0x000EC9F0u, "screen_quads_make", sub_000EC9F0, classes_glue_screen_quads_make, RET_INT, classes_writes_decline },
    { 0x00103ED0u, "flowing_text_delete", sub_00103ED0, classes_glue_flowing_text_delete, RET_INT, classes_writes_decline },
    { 0x000F86E0u, "class_2350a4_destroy", sub_000F86E0, classes_glue_class_2350a4_destroy, RET_VOID, classes_writes_decline },
    { 0x000F8970u, "scripted_delete", sub_000F8970, widgets_glue_scripted_delete, RET_INT, widgets_writes_decline },
    { 0x000FEDC0u, "gui_module_start", sub_000FEDC0, widgets_glue_gui_module_start, RET_VOID, widgets_writes_decline },
    { 0x000FEE00u, "gui_module_end", sub_000FEE00, widgets_glue_gui_module_end, RET_VOID, widgets_writes_decline },
    { 0x000FE710u, "gui_part_at_path", sub_000FE710, widgets_glue_gui_part_at_path, RET_INT, widgets_writes_gui_part_at_path },
    { 0x000FFD70u, "menu_module_start", sub_000FFD70, widgets_glue_menu_module_start, RET_VOID, widgets_writes_decline },
    { 0x00100C70u, "script_controllers_register", sub_00100C70, widgets_glue_script_controllers_register, RET_VOID, widgets_writes_decline },
    { 0x00101970u, "typeface_by_name", sub_00101970, widgets_glue_typeface_by_name, RET_INT, widgets_writes_decline },
    { 0x000F8E50u, "gui_widget_method_call", sub_000F8E50, widgets_glue_gui_widget_method_call, RET_INT, widgets_writes_decline },
    { 0x000FD8F0u, "menu_widget_method_call", sub_000FD8F0, widgets_glue_menu_widget_method_call, RET_INT, widgets_writes_decline },
    { 0x000FA2A0u, "model_widget_node", sub_000FA2A0, widgets_glue_model_widget_node, RET_INT, widgets_writes_decline },
    { 0x000FA4F0u, "moving_node_step", sub_000FA4F0, widgets_glue_moving_node_step, RET_AL, widgets_writes_decline },
    { 0x000FAD20u, "model_widget_model_set", sub_000FAD20, widgets_glue_model_widget_model_set, RET_AL, widgets_writes_decline },
    { 0x000FBCC0u, "widget_handler_push", sub_000FBCC0, widgets_glue_widget_handler_push, RET_INT, widgets_writes_widget_handler_push },
    { 0x000FBCF0u, "widget_table_text", sub_000FBCF0, widgets_glue_widget_table_text, RET_INT, widgets_writes_decline },
    { 0x000FBEA0u, "widget_construct", sub_000FBEA0, widgets_glue_widget_construct, RET_INT, widgets_writes_decline },
    { 0x000FD0B0u, "list_widget_model_set", sub_000FD0B0, widgets_glue_list_widget_model_set, RET_AL, widgets_writes_decline },
    { 0x000FDDA0u, "menu_destroy", sub_000FDDA0, widgets_glue_menu_destroy, RET_VOID, widgets_writes_decline },
    { 0x00100090u, "picture_destroy", sub_00100090, widgets_glue_picture_destroy, RET_VOID, widgets_writes_decline },
    { 0x00100440u, "picture_delete", sub_00100440, widgets_glue_picture_delete, RET_INT, widgets_writes_decline },
    { 0x00104100u, "shape_delete", sub_00104100, widgets_glue_shape_delete, RET_INT, widgets_writes_decline },
    { 0x00062DB0u, "script_create_register", sub_00062DB0, classes_glue_script_create_register, RET_VOID, classes_writes_script_create_register },
    { 0x0005E620u, "hud_classes_register", sub_0005E620, classes_glue_hud_classes_register, RET_VOID, classes_writes_decline },
    { 0x0010B660u, "object_functions_register", sub_0010B660, classes_glue_object_functions_register, RET_VOID, classes_writes_decline },
    { 0x00114520u, "music_functions_register", sub_00114520, classes_glue_music_functions_register, RET_VOID, classes_writes_decline },
    { 0x001146B0u, "weapon_event_functions_register", sub_001146B0, classes_glue_weapon_event_functions_register, RET_VOID, classes_writes_decline },
    { 0x00114A80u, "spawn_site_functions_register", sub_00114A80, classes_glue_spawn_site_functions_register, RET_VOID, classes_writes_decline },
    { 0x00114C50u, "weapon_functions_register", sub_00114C50, classes_glue_weapon_functions_register, RET_VOID, classes_writes_decline },
    { 0x0011A040u, "mesh_functions_register", sub_0011A040, classes_glue_mesh_functions_register, RET_VOID, classes_writes_decline },
    { 0x0011C6E0u, "task_functions_register", sub_0011C6E0, classes_glue_task_functions_register, RET_VOID, classes_writes_decline },
    { 0x0011E400u, "particle_functions_register", sub_0011E400, classes_glue_particle_functions_register, RET_VOID, classes_writes_decline },
    { 0x0005EA70u, "hud_classes_unregister", sub_0005EA70, classes_glue_hud_classes_unregister, RET_VOID, classes_writes_decline },
    { 0x0005C910u, "class_2361b8_delete", sub_0005C910, classes_glue_class_2361b8_delete, RET_INT, classes_writes_decline },
    { 0x0006D330u, "marked_things_delete", sub_0006D330, classes_glue_marked_things_delete, RET_VOID, classes_writes_decline },
    { 0x0006BCE0u, "game_objects_end", sub_0006BCE0, classes_glue_game_objects_end, RET_VOID, classes_writes_decline },
    { 0x0006ACA0u, "level_places_destroy", sub_0006ACA0, classes_glue_level_places_destroy, RET_VOID, classes_writes_decline },
    { 0x0005A5F0u, "timed_table_destroy", sub_0005A5F0, classes_glue_timed_table_destroy, RET_VOID, classes_writes_decline },
    { 0x00061A80u, "script_method_of_base", sub_00061A80, classes_glue_script_method_of_base, RET_INT, classes_writes_decline },
    { 0x00059480u, "class_229fb4_create", sub_00059480, classes_glue_class_229fb4_create, RET_INT, classes_writes_decline },
    { 0x0005DCA0u, "system_object_delete_from_third", sub_0005DCA0, classes_glue_system_object_delete_from_third, RET_INT, classes_writes_decline },
    { 0x000624B0u, "class_2350a4_delete", sub_000624B0, classes_glue_class_2350a4_delete, RET_INT, classes_writes_decline },
    { 0x00101010u, "block_picture_item_delete", sub_00101010, classes_glue_block_picture_item_delete, RET_INT, classes_writes_decline },
    { 0x0011A140u, "named_keeper_delete", sub_0011A140, classes_glue_named_keeper_delete, RET_INT, classes_writes_decline },
    { 0x0005C8F0u, "class_22a6b0_delete", sub_0005C8F0, classes_glue_class_22a6b0_delete, RET_INT, classes_writes_decline },
    { 0x0006DB80u, "class_22b848_delete", sub_0006DB80, classes_glue_class_22b848_delete, RET_INT, classes_writes_decline },
    { 0x001012C0u, "class_2354bc_delete", sub_001012C0, classes_glue_class_2354bc_delete, RET_INT, classes_writes_decline },
    { 0x000602B0u, "hud_display_22a944_construct", sub_000602B0, classes_glue_hud_display_22a944_construct, RET_INT, classes_writes_decline },
    { 0x000619F0u, "hud_display_22aa6c_construct", sub_000619F0, classes_glue_hud_display_22aa6c_construct, RET_INT, classes_writes_decline },
    { 0x00062270u, "hud_display_22aac4_construct", sub_00062270, classes_glue_hud_display_22aac4_construct, RET_INT, classes_writes_decline },
    { 0x000623F0u, "hud_display_22aaf0_construct", sub_000623F0, classes_glue_hud_display_22aaf0_construct, RET_INT, classes_writes_decline },
    { 0x000624F0u, "hud_display_22ab14_construct", sub_000624F0, classes_glue_hud_display_22ab14_construct, RET_INT, classes_writes_decline },
    { 0x00062910u, "hud_display_22abf8_construct", sub_00062910, classes_glue_hud_display_22abf8_construct, RET_INT, classes_writes_decline },
    { 0x00062B20u, "hud_display_22ac1c_construct", sub_00062B20, classes_glue_hud_display_22ac1c_construct, RET_INT, classes_writes_decline },
    { 0x00102370u, "class_235550_delete", sub_00102370, classes_glue_class_235550_delete, RET_INT, classes_writes_decline },
    { 0x00104050u, "class_2355e4_delete", sub_00104050, classes_glue_class_2355e4_delete, RET_INT, classes_writes_decline },
    { 0x00104510u, "class_235628_delete", sub_00104510, classes_glue_class_235628_delete, RET_INT, classes_writes_decline },
    { 0x00103E60u, "class_2355c4_destroy", sub_00103E60, classes_glue_class_2355c4_destroy, RET_VOID, classes_writes_decline },
    { 0x0008C2B0u, "class_22ecd8_destroy", sub_0008C2B0, classes_glue_class_22ecd8_destroy, RET_VOID, classes_writes_decline },
    { 0x00066610u, "class_22ae78_copy", sub_00066610, classes_glue_class_22ae78_copy, RET_INT, classes_writes_class_22ae78_copy },
    { 0x00063970u, "class_vtables_sample", sub_00063970, classes_glue_class_vtables_sample, RET_VOID, classes_writes_decline },
    { 0x000838F0u, "owner_of_parts_delete", sub_000838F0, classes_glue_owner_of_parts_delete, RET_INT, classes_writes_decline },
    { 0x0007B150u, "acting_part_delete", sub_0007B150, classes_glue_acting_part_delete, RET_INT, classes_writes_decline },
    { 0x00092120u, "class_22eff0_delete", sub_00092120, classes_glue_class_22eff0_delete, RET_INT, classes_writes_decline },
    { 0x0008DB10u, "character_group_delete", sub_0008DB10, classes_glue_character_group_delete, RET_INT, classes_writes_decline },
    { 0x00089720u, "powerup_keeper_delete", sub_00089720, classes_glue_powerup_keeper_delete, RET_INT, classes_writes_decline },
    { 0x000764C0u, "polled_set_delete", sub_000764C0, classes_glue_polled_set_delete, RET_INT, classes_writes_decline },
    { 0x00081490u, "listener_with_list_delete", sub_00081490, classes_glue_listener_with_list_delete, RET_INT, classes_writes_decline },
    { 0x0007BF60u, "class_22c738_delete", sub_0007BF60, classes_glue_class_22c738_delete, RET_INT, classes_writes_decline },
    { 0x0010D4A0u, "class_235ca8_delete", sub_0010D4A0, classes_glue_class_235ca8_delete, RET_INT, classes_writes_decline },
    { 0x0011C820u, "prop_base_delete", sub_0011C820, classes_glue_prop_base_delete, RET_INT, classes_writes_prop_base_delete },
    { 0x0011C6F0u, "class_236ab8_construct", sub_0011C6F0, classes_glue_class_236ab8_construct, RET_INT, classes_writes_decline },
    { 0x00068B50u, "class_22afa4_delete", sub_00068B50, classes_glue_class_22afa4_delete, RET_INT, classes_writes_decline },
    { 0x000665F0u, "object_pair_table_delete", sub_000665F0, classes_glue_object_pair_table_delete, RET_INT, classes_writes_decline },
    { 0x000C3A10u, "add_14", sub_000C3A10, leaves_glue_add_14, RET_INT, leaves_writes_ecx_14_4 },
    { 0x000FBFF0u, "list_move_to_tail", sub_000FBFF0, lists_glue_list_move_to_tail, RET_INT, lists_writes_list_move_to_tail },
    { 0x000F8160u, "bitstream_read_bytes", sub_000F8160, memory_glue_bitstream_read_bytes, RET_INT, memory_writes_bitstream_read_bytes },
    { 0x000F83D0u, "text_stored_bytes", sub_000F83D0, memory_glue_text_stored_bytes, RET_INT, memory_writes_text_stored_bytes },
    { 0x001013E0u, "text_with_values", sub_001013E0, memory_glue_text_with_values, RET_INT, memory_writes_decline },
    { 0x000F8250u, "runs_unpack", sub_000F8250, memory_glue_runs_unpack, RET_INT, memory_writes_runs_unpack },
    { 0x000F84A0u, "text_get", sub_000F84A0, memory_glue_text_get, RET_INT, memory_writes_text_get },
    { 0x000F7FC0u, "particle_pool_construct", sub_000F7FC0, memory_glue_particle_pool_construct, RET_INT, memory_writes_decline },
    { 0x0006B7E0u, "is_e60ee861_or_4bc2f208", sub_0006B7E0, ids_glue_is_e60ee861_or_4bc2f208, RET_INT, leaves_writes_none },
    { 0x001131D0u, "list_18_find", sub_001131D0, lists_glue_list_18_find, RET_INT, leaves_writes_none },
    { 0x000417A0u, "flags_any", sub_000417A0, leaves_glue_flags_any, RET_INT, leaves_writes_none },
    { 0x00105C20u, "flag_c6_and_189", sub_00105C20, leaves_glue_flag_c6_and_189, RET_INT, leaves_writes_none },
    { 0x0001E280u, "copy_tagged16", sub_0001E280, leaves_glue_copy_tagged16, RET_INT, leaves_writes_ecx_16b },
    { 0x00066840u, "field_40_24_or_4", sub_00066840, leaves_glue_field_40_24_or_4, RET_INT, leaves_writes_none },
    { 0x00066850u, "drawable_position", sub_00066850, leaves_glue_drawable_position, RET_INT, leaves_writes_none },
    { 0x00108000u, "set_flag_80", sub_00108000, leaves_glue_set_flag_80, RET_INT, leaves_writes_owner_2c },
    { 0x000F3360u, "lod_level_distance", sub_000F3360, leaves_glue_lod_level_distance, RET_ST0, leaves_writes_none },
    { 0x000507B0u, "pool_thread_free_list", sub_000507B0, lists_glue_pool_thread_free_list, RET_INT, lists_writes_pool_thread_free_list },
    { 0x0006D4B0u, "pooled_list_init_bytes20", sub_0006D4B0, lists_glue_pooled_list_init_bytes20, RET_INT, lists_writes_pooled_list_init_bytes20 },
    { 0x00066780u, "pooled_list_init_bytes100", sub_00066780, lists_glue_pooled_list_init_bytes100, RET_INT, lists_writes_pooled_list_init_bytes100 },
    { 0x00061320u, "pooled_list_init_bytes24", sub_00061320, lists_glue_pooled_list_init_bytes24, RET_INT, lists_writes_pooled_list_init_bytes24 },
    { 0x000F8C90u, "pair_list_construct", sub_000F8C90, lists_glue_pair_list_construct, RET_INT, lists_writes_pair_list_construct },
    { 0x000FD6F0u, "queue_list_construct", sub_000FD6F0, lists_glue_queue_list_construct, RET_INT, lists_writes_queue_list_construct },
    { 0x001030D0u, "text_piece_list_construct", sub_001030D0, lists_glue_text_piece_list_construct, RET_INT, lists_writes_text_piece_list_construct },
    { 0x00075470u, "construct_thread_pool", sub_00075470, lists_glue_construct_thread_pool, RET_INT, lists_writes_construct_thread_pool },
    { 0x00075430u, "pool_release", sub_00075430, lists_glue_pool_release, RET_VOID, lists_writes_pool_release },
    { 0x00081140u, "pooled_list_construct", sub_00081140, lists_glue_pooled_list_construct, RET_INT, lists_writes_pooled_list_construct },
    { 0x000748F0u, "list_insert_value16", sub_000748F0, lists_glue_list_insert_value16, RET_INT, lists_writes_list_insert_value16 },
    { 0x000709E0u, "owning_list_erase", sub_000709E0, lists_glue_owning_list_erase, RET_VOID, objects_writes_decline },
    { 0x00070CF0u, "member_owner_destroy", sub_00070CF0, lists_glue_member_owner_destroy, RET_VOID, objects_writes_decline },
    { 0x00081380u, "listener_with_list_destruct", sub_00081380, lists_glue_listener_with_list_destruct, RET_VOID, objects_writes_decline },
    { 0x0006D860u, "marked_things_destroy", sub_0006D860, lists_glue_marked_things_destroy, RET_VOID, objects_writes_decline },
    { 0x00081420u, "listener_with_list_construct", sub_00081420, lists_glue_listener_with_list_construct, RET_INT, lists_writes_decline },
    { 0x0008D880u, "character_group_destruct", sub_0008D880, lists_glue_character_group_destruct, RET_VOID, lists_writes_decline },
    { 0x000894E0u, "powerup_keeper_destruct", sub_000894E0, lists_glue_powerup_keeper_destruct, RET_VOID, lists_writes_decline },
    { 0x00076240u, "polled_set_destruct", sub_00076240, lists_glue_polled_set_destruct, RET_VOID, lists_writes_decline },
    { 0x0006B080u, "landing_zones_destruct", sub_0006B080, lists_glue_landing_zones_destruct, RET_VOID, lists_writes_decline },
    { 0x0008C370u, "is_one_of_four_ids_b", sub_0008C370, ids_glue_is_one_of_four_ids_b, RET_INT, leaves_writes_none },
    { 0x001161B0u, "reset_114", sub_001161B0, classes_glue_reset_114, RET_INT, classes_writes_ecx_114_20 },
    { 0x000FBC60u, "set_flag_4", sub_000FBC60, leaves_glue_set_flag_4, RET_INT, leaves_writes_set_flag_4 },
    { 0x000C0A40u, "set_vec4_40", sub_000C0A40, leaves_glue_set_vec4_40, RET_INT, leaves_writes_ecx_40_16 },
    { 0x00089870u, "table_249ae0_at", sub_00089870, arrays_glue_table_249ae0_at, RET_INT, leaves_writes_none },
    { 0x00089850u, "index_below_3", sub_00089850, arrays_glue_index_below_3, RET_INT, leaves_writes_none },
    { 0x0010C4D0u, "construct_two_lists", sub_0010C4D0, lists_glue_construct_two_lists, RET_INT, lists_writes_ecx_30b },
    { 0x0010D710u, "class_235d8c_destroy", sub_0010D710, classes_glue_class_235d8c_destroy, RET_VOID, classes_writes_class_235d8c_destroy },
    { 0x0010D850u, "class_235d8c_delete", sub_0010D850, classes_glue_class_235d8c_delete, RET_INT, classes_writes_class_235d8c_delete },
    { 0x0010E150u, "construct_235dc8", sub_0010E150, classes_glue_construct_235dc8, RET_INT, classes_writes_ecx_1a },
    { 0x000C36D0u, "init_c36d0", sub_000C36D0, classes_glue_init_c36d0, RET_INT, leaves_writes_ecx_18 },
    { 0x00165160u, "construct_23a35c", sub_00165160, nodes_glue_construct_23a35c, RET_INT, nodes_writes_construct_23a35c },
    { 0x00101300u, "widen_string", sub_00101300, memory_glue_widen_string, RET_INT, memory_writes_widen_string },
    { 0x000D5480u, "ascii_lower", sub_000D5480, memory_glue_ascii_lower, RET_INT, leaves_writes_none },
    { 0x000C8260u, "mat3_transform3", sub_000C8260, geometry_glue_mat3_transform3, RET_INT, geometry_writes_ecx_48 },
    { 0x000E6380u, "handle_position", sub_000E6380, handles_glue_handle_position, RET_INT, handles_writes_edx_12 },
    { 0x000F35B0u, "list_append", sub_000F35B0, lists_glue_list_append, RET_INT, lists_writes_list_append },
    { 0x000F3540u, "listeners_tell", sub_000F3540, lists_glue_listeners_tell, RET_VOID, lod_writes_decline },
    { 0x000E8600u, "construct_234abc", sub_000E8600, classes_glue_construct_234abc, RET_INT, leaves_writes_ecx_2c },
    { 0x00031BF0u, "construct_owner_list8", sub_00031BF0, lists_glue_construct_owner_list8, RET_INT, leaves_writes_ecx_18 },
    { 0x00035760u, "construct_owner_12", sub_00035760, classes_glue_construct_owner_12, RET_INT, classes_writes_ecx_12x },
    { 0x0004F6B0u, "select_keyed16", sub_0004F6B0, arrays_glue_select_keyed16, RET_INT, arrays_writes_ecx_10_4 },
    { 0x000D09B0u, "slot_2789b0_from_handle", sub_000D09B0, handles_glue_slot_2789b0_from_handle, RET_INT, leaves_writes_none },
    { 0x00107960u, "material_block", sub_00107960, leaves_glue_material_block, RET_INT, leaves_writes_none },
    { 0x00164B50u, "construct_23a2d8", sub_00164B50, nodes_glue_construct_23a2d8, RET_INT, nodes_writes_ecx_64 },
    { 0x000CE5C0u, "store_in_free_slot", sub_000CE5C0, arrays_glue_store_in_free_slot, RET_INT, arrays_writes_store_in_free_slot },
    { 0x000B9AA0u, "strcmp_b9aa0", sub_000B9AA0, memory_glue_strcmp_b9aa0, RET_INT, leaves_writes_none },
    { 0x000F8D40u, "screen_list_and_size_make", sub_000F8D40, lists_glue_screen_list_and_size_make, RET_VOID, lists_writes_screen_list_and_size_make },
    { 0x000FA240u, "scene_node_at_path", sub_000FA240, lists_glue_scene_node_at_path, RET_INT, lod_writes_decline },
    { 0x000F8CF0u, "list_erase_range", sub_000F8CF0, lists_glue_list_erase_range, RET_INT, lists_writes_list_erase_range },
    { 0x0006D560u, "marked_object_release", sub_0006D560, lists_glue_marked_object_release, RET_VOID, objects_writes_decline },
    { 0x00061920u, "pooled_lists_destroy", sub_00061920, lists_glue_pooled_lists_destroy, RET_VOID, lists_writes_pooled_lists_destroy },
    { 0x00105400u, "held_object_list_erase", sub_00105400, lists_glue_held_object_list_erase, RET_VOID, lists_writes_decline },
    { 0x000B9690u, "array_at_offset", sub_000B9690, arrays_glue_array_at_offset, RET_INT, leaves_writes_none },
    { 0x000C0330u, "get_pair_60", sub_000C0330, leaves_glue_get_pair_60, RET_INT, leaves_writes_arg0_32 },
    { 0x00093C90u, "construct_owner_scale", sub_00093C90, classes_glue_construct_owner_scale, RET_INT, classes_writes_ecx_11 },
    { 0x000CFE90u, "retarget", sub_000CFE90, timing_glue_retarget, RET_INT, timing_writes_retarget },
    { 0x000CFF00u, "loop_time_set", sub_000CFF00, timing_glue_loop_time_set, RET_VOID, timing_writes_loop_time_set },
    { 0x00082340u, "time_since_stamp", sub_00082340, timing_glue_time_since_stamp, RET_ST0, small_writes_none },
    { 0x0010BEB0u, "targets_retarget_now", sub_0010BEB0, timing_glue_targets_retarget_now, RET_INT, timing_writes_targets_retarget_now },
    { 0x000594A0u, "held_targets_set", sub_000594A0, timing_glue_held_targets_set, RET_VOID, timing_writes_held_targets_set },
    { 0x0010BF40u, "targets_bias", sub_0010BF40, timing_glue_targets_bias, RET_INT, timing_writes_targets_bias },
    { 0x0010EA10u, "random_triple_set", sub_0010EA10, rng_glue_random_triple_set, RET_INT, rng_writes_random_triple_set },
    { 0x0010C140u, "targets_emit", sub_0010C140, timing_glue_targets_emit, RET_AL, timing_writes_targets_emit },
    { 0x0011ADD0u, "emitter_entry", sub_0011ADD0, timing_glue_emitter_entry, RET_INT, timing_writes_emitter_entry },
    { 0x0011CE20u, "emit_chain_push", sub_0011CE20, timing_glue_emit_chain_push, RET_AL, timing_writes_emit_chain_push },
    { 0x000C39E0u, "sub_delta", sub_000C39E0, leaves_glue_sub_delta, RET_INT, leaves_writes_ecx_c_16 },
    { 0x000D3C80u, "construct_23360c", sub_000D3C80, classes_glue_construct_23360c, RET_INT, classes_writes_ecx_81 },
    { 0x000B9170u, "on_chain_c", sub_000B9170, lists_glue_on_chain_c, RET_INT, leaves_writes_arg0_byte },
    { 0x000C2750u, "set_2c_ec", sub_000C2750, leaves_glue_set_2c_ec, RET_INT, leaves_writes_set_2c_ec },
    { 0x000C28D0u, "inverse_scale", sub_000C28D0, geometry_glue_inverse_scale, RET_INT, leaves_writes_ecx_e0_16 },
    { 0x000C8680u, "scale_block_c8680", sub_000C8680, geometry_glue_scale_block_c8680, RET_INT, geometry_writes_scale_block_c8680 },
    { 0x000FBF40u, "scripted_members_destroy", sub_000FBF40, lists_glue_scripted_members_destroy, RET_VOID, lod_writes_decline },
    { 0x000FBF90u, "list_move_to_head", sub_000FBF90, lists_glue_list_move_to_head, RET_INT, lists_writes_list_move_to_head },
    { 0x000FBE50u, "intrusive_list_delete_range", sub_000FBE50, lists_glue_intrusive_list_delete_range, RET_VOID, lists_writes_decline },
    { 0x000B9350u, "construct_23109c", sub_000B9350, nodes_glue_construct_23109c, RET_INT, leaves_writes_ecx_28b },
    { 0x000BB0F0u, "clear_dword_60", sub_000BB0F0, arrays_glue_clear_dword_60, RET_INT, arrays_writes_clear_dword_60 },
    { 0x000DA800u, "block_usable_size", sub_000DA800, memory_glue_block_usable_size, RET_INT, leaves_writes_none },
    { 0x000E63C0u, "handle_alloc", sub_000E63C0, handles_glue_handle_alloc, RET_INT, handles_writes_handle_alloc },
    { 0x000E6A90u, "owner_textures_ask", sub_000E6A90, handles_glue_owner_textures_ask, RET_VOID, handles_writes_decline },
    { 0x000E6790u, "texture_handle_alloc", sub_000E6790, handles_glue_texture_handle_alloc, RET_INT, handles_writes_decline },
    { 0x000E6770u, "texture_data_ready", sub_000E6770, handles_glue_texture_data_ready, RET_VOID, handles_writes_decline },
    { 0x0010EDC0u, "angle_gap", sub_0010EDC0, geometry_glue_angle_gap, RET_ST0, leaves_writes_none },
    { 0x000D99E0u, "span_absorb", sub_000D99E0, memory_glue_span_absorb, RET_INT, leaves_writes_ecx_8_8 },
    { 0x000C8210u, "scale_rows_by_x", sub_000C8210, geometry_glue_scale_rows_by_x, RET_INT, geometry_writes_ecx_48 },
    { 0x0011D260u, "construct_236b94", sub_0011D260, classes_glue_construct_236b94, RET_INT, classes_writes_ecx_41 },
    { 0x000D9A10u, "pick_8_or_c", sub_000D9A10, memory_glue_pick_8_or_c, RET_INT, leaves_writes_none },
    { 0x000FA450u, "construct_fa450", sub_000FA450, classes_glue_construct_fa450, RET_INT, classes_writes_ecx_70 },
    { 0x000B9B90u, "strlen_b9b90", sub_000B9B90, memory_glue_strlen_b9b90, RET_INT, leaves_writes_none },
    { 0x00117FD0u, "list_append_out", sub_00117FD0, lists_glue_list_append_out, RET_INT, lists_writes_list_append_out },
    { 0x000C2280u, "attach_source_c0", sub_000C2280, leaves_glue_attach_source_c0, RET_INT, leaves_writes_attach_source_c0 },
    { 0x000AB300u, "is_one_of_four_ids_c", sub_000AB300, ids_glue_is_one_of_four_ids_c, RET_INT, leaves_writes_none },
    { 0x000C7970u, "layout_desc", sub_000C7970, leaves_glue_layout_desc, RET_INT, leaves_writes_arg0_16 },
    { 0x00121C70u, "construct_236fa8", sub_00121C70, classes_glue_construct_236fa8, RET_INT, leaves_writes_ecx_8 },
    { 0x000B9BF0u, "memset_b9bf0", sub_000B9BF0, memory_glue_memset_b9bf0, RET_INT, memory_writes_memset_b9bf0 },
    { 0x0007DED0u, "set_rec70_10", sub_0007DED0, arrays_glue_set_rec70_10, RET_INT, arrays_writes_set_rec70_10 },
    { 0x0003A4B0u, "construct_228a40", sub_0003A4B0, classes_glue_construct_228a40, RET_INT, leaves_writes_ecx_12c },
    { 0x0003A4F0u, "construct_228a50", sub_0003A4F0, classes_glue_construct_228a50, RET_INT, leaves_writes_ecx_8 },
    { 0x0003A320u, "construct_226f44", sub_0003A320, classes_glue_construct_226f44, RET_INT, classes_writes_ecx_11 },
    { 0x00087F30u, "is_one_of_five_ids_b", sub_00087F30, ids_glue_is_one_of_five_ids_b, RET_INT, leaves_writes_none },
    { 0x000C0660u, "construct_231b10", sub_000C0660, nodes_glue_construct_231b10, RET_INT, nodes_writes_ecx_8c },
    { 0x0004B120u, "set_vec_4b120", sub_0004B120, leaves_glue_set_vec_4b120, RET_INT, leaves_writes_set_vec_4b120 },
    { 0x000C05D0u, "construct_2315f0", sub_000C05D0, nodes_glue_construct_2315f0, RET_INT, nodes_writes_construct_2315f0 },
    { 0x0011EEA0u, "reset_114b", sub_0011EEA0, classes_glue_reset_114b, RET_INT, classes_writes_ecx_114_20 },
    { 0x00070840u, "list_60_find", sub_00070840, lists_glue_list_60_find, RET_INT, leaves_writes_none },
    { 0x000D7CB0u, "cubic_d7cb0", sub_000D7CB0, geometry_glue_cubic_d7cb0, RET_ST0, leaves_writes_none },
    { 0x0005BE40u, "tween_advance", sub_0005BE40, geometry_glue_tween_advance, RET_INT, geometry_writes_tween_advance },
    { 0x000FBD60u, "list_44_find_2c", sub_000FBD60, lists_glue_list_44_find_2c, RET_INT, leaves_writes_none },
    { 0x000FBD90u, "part_at_path", sub_000FBD90, lists_glue_part_at_path, RET_INT, lod_writes_decline },
    { 0x00021380u, "wrap_21380", sub_00021380, geometry_glue_wrap_21380, RET_ST0, leaves_writes_none },
    { 0x000E33D0u, "hash_insert", sub_000E33D0, arrays_glue_hash_insert, RET_INT, arrays_writes_hash_insert },
    { 0x000DB5E0u, "mode16_handlers", sub_000DB5E0, leaves_glue_mode16_handlers, RET_INT, leaves_writes_mode16_handlers },
    { 0x0011D740u, "reset_c4", sub_0011D740, classes_glue_reset_c4, RET_INT, classes_writes_ecx_c4_16 },
    { 0x0011D6D0u, "counted_object_finish", sub_0011D6D0, classes_glue_counted_object_finish, RET_VOID, classes_writes_decline },
    { 0x0011D930u, "prop_event_do", sub_0011D930, classes_glue_prop_event_do, RET_VOID, classes_writes_decline },
    { 0x0011DA00u, "prop_track_step", sub_0011DA00, classes_glue_prop_track_step, RET_VOID, classes_writes_decline },
    { 0x00188840u, "construct_23e03c", sub_00188840, nodes_glue_construct_23e03c, RET_INT, nodes_writes_construct_23e03c },
    { 0x000B9C20u, "string_starts_with", sub_000B9C20, memory_glue_string_starts_with, RET_INT, leaves_writes_arg0_byte },
    { 0x000D7870u, "copy_rows3x3", sub_000D7870, geometry_glue_copy_rows3x3, RET_INT, leaves_writes_ecx_2c },
    { 0x0011D500u, "construct_236bcc", sub_0011D500, classes_glue_construct_236bcc, RET_INT, leaves_writes_ecx_8 },
    { 0x001163B0u, "release_to_free_list", sub_001163B0, lists_glue_release_to_free_list, RET_INT, lists_writes_release_to_free_list },
    { 0x001171C0u, "pushing_pool_take", sub_001171C0, lists_glue_pushing_pool_take, RET_INT, lists_writes_pushing_pool_take },
    { 0x001175E0u, "part_pool_a_take", sub_001175E0, lists_glue_part_pool_a_take, RET_INT, lists_writes_part_pool_take },
    { 0x001176A0u, "part_pool_b_take", sub_001176A0, lists_glue_part_pool_b_take, RET_INT, lists_writes_part_pool_take },
    { 0x00118030u, "placed_object_pool_take", sub_00118030, lists_glue_placed_object_pool_take, RET_INT, lists_writes_placed_object_pool_take },
    { 0x0011A420u, "source_pool_take", sub_0011A420, lists_glue_source_pool_take, RET_INT, lists_writes_source_pool_take },
    { 0x0011CCE0u, "chain_link_pool_take", sub_0011CCE0, lists_glue_chain_link_pool_take, RET_INT, lists_writes_pushing_pool_take },
    { 0x00116770u, "placed_object_pool_empty", sub_00116770, lists_glue_placed_object_pool_empty, RET_VOID, lists_writes_placed_object_pool_empty },
    { 0x00116820u, "source_pool_empty", sub_00116820, lists_glue_source_pool_empty, RET_VOID, lists_writes_source_pool_empty },
    { 0x001168A0u, "chain_link_pool_empty", sub_001168A0, lists_glue_chain_link_pool_empty, RET_VOID, lists_writes_chain_link_pool_empty },
    { 0x00117D50u, "pushing_pool_empty", sub_00117D50, lists_glue_pushing_pool_empty, RET_VOID, lists_writes_pushing_pool_empty },
    { 0x00116B50u, "list_unlink_out", sub_00116B50, lists_glue_list_unlink_out, RET_INT, lists_writes_list_unlink_out },
    { 0x000E7AC0u, "construct_2348f0", sub_000E7AC0, classes_glue_construct_2348f0, RET_INT, leaves_writes_ecx_28b },
    { 0x00146070u, "init_empty_sentinel", sub_00146070, classes_glue_init_empty_sentinel, RET_INT, leaves_writes_ecx_12c },
    { 0x000FF340u, "push_rec12", sub_000FF340, arrays_glue_push_rec12, RET_INT, arrays_writes_push_rec12 },
    { 0x0002E9D0u, "is_one_of_eight_ids", sub_0002E9D0, ids_glue_is_one_of_eight_ids, RET_INT, leaves_writes_none },
    { 0x0007DCD0u, "id_bit_22c85c", sub_0007DCD0, ids_glue_id_bit_22c85c, RET_INT, leaves_writes_none },
    { 0x000B8830u, "quat_from_axis_angle", sub_000B8830, geometry_glue_quat_from_axis_angle, RET_INT, leaves_writes_ecx_16b },
    { 0x000D9F90u, "nonzero_04", sub_000D9F90, leaves_glue_nonzero_04, RET_INT, leaves_writes_none },
    { 0x000DA4A0u, "take_pair_4", sub_000DA4A0, leaves_glue_take_pair_4, RET_INT, leaves_writes_take_pair_4 },
    { 0x000DED30u, "mark_by_key_13ac", sub_000DED30, leaves_glue_mark_by_key_13ac, RET_INT, leaves_writes_mark_by_key_13ac },
    { 0x000FF1C0u, "record_248_entry12", sub_000FF1C0, records_glue_record_248_entry12, RET_INT, leaves_writes_none },
    { 0x001105C0u, "pick_dc_source", sub_001105C0, leaves_glue_pick_dc_source, RET_INT, leaves_writes_arg0_dc_4 },
    { 0x00128B30u, "refresh_pos_2c", sub_00128B30, leaves_glue_refresh_pos_2c, RET_INT, leaves_writes_ecx_2c_12 },
    { 0x0010D940u, "init_sentinel_pair", sub_0010D940, classes_glue_init_sentinel_pair, RET_INT, leaves_writes_ecx_8 },
    { 0x00088470u, "event_queue_push", sub_00088470, lists_glue_event_queue_push, RET_INT, lists_writes_event_queue_push },
    { 0x001165F0u, "release_to_free_list_140", sub_001165F0, lists_glue_release_to_free_list_140, RET_INT, lists_writes_release_140 },
    { 0x0011E4D0u, "index_slot_link_newest", sub_0011E4D0, lists_glue_index_slot_link_newest, RET_INT, lists_writes_index_slot_link_newest },
    { 0x00116710u, "release_to_free_list_08", sub_00116710, lists_glue_release_to_free_list_08, RET_INT, lists_writes_release_08 },
    { 0x0008DC70u, "is_ee6c29ec_or_55546bf7", sub_0008DC70, ids_glue_is_ee6c29ec_or_55546bf7, RET_INT, leaves_writes_none },
    { 0x000D1D80u, "set_masked_floats", sub_000D1D80, timing_glue_set_masked_floats, RET_INT, timing_writes_ecx_8dc_32 },
    { 0x001024F0u, "rewind_1024f0", sub_001024F0, leaves_glue_rewind_1024f0, RET_INT, leaves_writes_ecx_24 },
    { 0x00116AF0u, "release_object_by_kind", sub_00116AF0, lists_glue_release_object_by_kind, RET_INT, lists_writes_release_object_by_kind },
    { 0x00116A90u, "release_object_by_hash", sub_00116A90, lists_glue_release_object_by_hash, RET_INT, lists_writes_release_object_by_hash },
    { 0x001169E0u, "release_object_by_name", sub_001169E0, lists_glue_release_object_by_name, RET_INT, lists_writes_release_object_by_name },
    { 0x0005A4F0u, "object_check_gate", sub_0005A4F0, objects_glue_object_check_gate, RET_INT, leaves_writes_none },
    { 0x00116530u, "release_to_free_list_44", sub_00116530, lists_glue_release_to_free_list_44, RET_INT, lists_writes_release_44 },
    { 0x00116410u, "release_to_free_list_120", sub_00116410, lists_glue_release_to_free_list_120, RET_INT, lists_writes_release_120 },
    { 0x00116B80u, "effect_group_take", sub_00116B80, lists_glue_effect_group_take, RET_INT, objects_writes_decline },
    { 0x00116E20u, "quad_stream_take", sub_00116E20, lists_glue_quad_stream_take, RET_INT, objects_writes_decline },
    { 0x00116F20u, "solid_stream_take", sub_00116F20, lists_glue_solid_stream_take, RET_INT, objects_writes_decline },
    { 0x00117810u, "long_emitter_pool_empty", sub_00117810, lists_glue_long_emitter_pool_empty, RET_VOID, objects_writes_decline },
    { 0x00117760u, "effect_group_pool_empty", sub_00117760, lists_glue_effect_group_pool_empty, RET_VOID, lists_writes_decline },
    { 0x001178A0u, "figure_emitter_pool_empty", sub_001178A0, lists_glue_figure_emitter_pool_empty, RET_VOID, lists_writes_decline },
    { 0x00117950u, "bone_emitter_pool_empty", sub_00117950, lists_glue_bone_emitter_pool_empty, RET_VOID, lists_writes_decline },
    { 0x00117C10u, "turned_stream_pool_empty", sub_00117C10, lists_glue_turned_stream_pool_empty, RET_VOID, lists_writes_decline },
    { 0x00117CC0u, "pushing_at_pool_empty", sub_00117CC0, lists_glue_pushing_at_pool_empty, RET_VOID, lists_writes_decline },
    { 0x00116D40u, "bone_emitter_pool_take", sub_00116D40, lists_glue_bone_emitter_pool_take, RET_INT, lists_writes_bone_emitter_pool_take },
    { 0x00117330u, "effect_stream_of_kind", sub_00117330, lists_glue_effect_stream_of_kind, RET_INT, lists_writes_decline },
    { 0x001173B0u, "effect_pushing_make", sub_001173B0, lists_glue_effect_pushing_make, RET_INT, lists_writes_decline },
    { 0x00116270u, "effect_grid_make", sub_00116270, lists_glue_effect_grid_make, RET_VOID, lists_writes_decline },
    { 0x00116920u, "effect_manager_close", sub_00116920, lists_glue_effect_manager_close, RET_VOID, lists_writes_decline },
    { 0x00117A00u, "short_emitter_pool_empty", sub_00117A00, lists_glue_short_emitter_pool_empty, RET_VOID, objects_writes_decline },
    { 0x000605F0u, "construct_from7", sub_000605F0, classes_glue_construct_from7, RET_INT, leaves_writes_ecx_3c },
    { 0x000FA2F0u, "msg_flag_20", sub_000FA2F0, leaves_glue_msg_flag_20, RET_INT, leaves_writes_msg_flag_20 },
    { 0x00118000u, "list_find_node", sub_00118000, lists_glue_list_find_node, RET_INT, leaves_writes_arg0_4 },
    { 0x0012C060u, "construct_2377c8", sub_0012C060, classes_glue_construct_2377c8, RET_INT, classes_writes_ecx_4c },
    { 0x00018FB0u, "set_bit_d0", sub_00018FB0, leaves_glue_set_bit_d0, RET_INT, leaves_writes_ecx_d0_4 },
    { 0x0006B730u, "recognise_id_6b730", sub_0006B730, ids_glue_recognise_id_6b730, RET_INT, ids_writes_ecx_4_8 },
    { 0x00043370u, "is_one_of_three_ids_b", sub_00043370, ids_glue_is_one_of_three_ids_b, RET_INT, leaves_writes_none },
    { 0x00067450u, "init_67450", sub_00067450, classes_glue_init_67450, RET_INT, classes_writes_ecx_34 },
    { 0x0010DB90u, "vertex_part_end", sub_0010DB90, vertex_glue_vertex_part_end, RET_INT, leaves_writes_none },
    { 0x00131540u, "set_5c_mirror", sub_00131540, leaves_glue_set_5c_mirror, RET_INT, leaves_writes_set_5c_mirror },
    { 0x0018CB80u, "init_18cb80", sub_0018CB80, classes_glue_init_18cb80, RET_INT, classes_writes_ecx_59 },
    { 0x0001A790u, "construct_from4", sub_0001A790, classes_glue_construct_from4, RET_INT, classes_writes_ecx_44 },
    { 0x0006AD10u, "list_push_pooled", sub_0006AD10, lists_glue_list_push_pooled, RET_INT, lists_writes_list_push_pooled },
    { 0x0010DC10u, "vertex_part_end3", sub_0010DC10, vertex_glue_vertex_part_end3, RET_INT, leaves_writes_none },
    { 0x0010DBD0u, "vertex_part_end2", sub_0010DBD0, vertex_glue_vertex_part_end2, RET_INT, leaves_writes_none },
    { 0x00112E90u, "set_14_if_changed", sub_00112E90, leaves_glue_set_14_if_changed, RET_INT, leaves_writes_ecx_14_4 },
    { 0x0004C060u, "global_25fcec_chain", sub_0004C060, globals_glue_global_25fcec_chain, RET_INT, leaves_writes_none },
    { 0x000C0B00u, "copy_30_c0", sub_000C0B00, leaves_glue_copy_30_c0, RET_INT, leaves_writes_arg0_30_90 },
    { 0x000C6AE0u, "construct_2320d8", sub_000C6AE0, nodes_glue_construct_2320d8, RET_INT, leaves_writes_ecx_12c },
    { 0x000D0960u, "slot_2789b0_claim", sub_000D0960, handles_glue_slot_2789b0_claim, RET_INT, handles_writes_slot_2789b0_claim },
    { 0x000D7F40u, "cubic_segment_setup", sub_000D7F40, geometry_glue_cubic_segment_setup, RET_INT, leaves_writes_ecx_18b },
    { 0x000D8C60u, "spline_path_setup", sub_000D8C60, geometry_glue_spline_path_setup, RET_VOID, geometry_writes_spline_path },
    { 0x000D7E20u, "cubic3_at", sub_000D7E20, geometry_glue_cubic3_at, RET_INT, geometry_writes_cubic3_at },
    { 0x000D7CD0u, "cubic3_segment_setup", sub_000D7CD0, geometry_glue_cubic3_segment_setup, RET_VOID, geometry_writes_cubic3 },
    { 0x0011C080u, "timed_state_start", sub_0011C080, timing_glue_timed_state_start, RET_INT, timing_writes_ecx_10_15 },
    { 0x0012C120u, "is_b56127fa_or_ffee9e41", sub_0012C120, ids_glue_is_b56127fa_or_ffee9e41, RET_INT, leaves_writes_none },
    { 0x00133220u, "refresh_34", sub_00133220, leaves_glue_refresh_34, RET_INT, leaves_writes_ecx_34_16 },
    { 0x00181050u, "construct_23d758", sub_00181050, nodes_glue_construct_23d758, RET_INT, nodes_writes_construct_23d758 },
    { 0x0010DAC0u, "vertex_size", sub_0010DAC0, vertex_glue_vertex_size, RET_INT, leaves_writes_none },
    { 0x00122720u, "flag_2867f4_clear", sub_00122720, globals_glue_flag_2867f4_clear, RET_INT, leaves_writes_none },
    { 0x00139960u, "attach_child_244", sub_00139960, leaves_glue_attach_child_244, RET_INT, leaves_writes_attach_child_244 },
    { 0x00042B70u, "sum_records_a8", sub_00042B70, leaves_glue_sum_records_a8, RET_ST0, leaves_writes_none },
    { 0x000889F0u, "is_one_of_five_ids_c", sub_000889F0, ids_glue_is_one_of_five_ids_c, RET_INT, leaves_writes_none },
    { 0x00097B30u, "attach_source_2c", sub_00097B30, leaves_glue_attach_source_2c, RET_INT, leaves_writes_ecx_2c_11 },
    { 0x000CE870u, "count_used_3404", sub_000CE870, arrays_glue_count_used_3404, RET_INT, leaves_writes_none },
    { 0x000E0BB0u, "project_linear", sub_000E0BB0, geometry_glue_project_linear, RET_INT, geometry_writes_arg1_8 },
    { 0x000FD750u, "message_queue_make", sub_000FD750, lists_glue_message_queue_make, RET_VOID, lists_writes_message_queue_make },
    { 0x000FD7A0u, "list_drop_last", sub_000FD7A0, lists_glue_list_drop_last, RET_INT, lists_writes_list_drop_last },
    { 0x000FF3C0u, "set_flag_4_record", sub_000FF3C0, records_glue_set_flag_4_record, RET_INT, records_writes_set_flag_4_record },
    { 0x000FFC60u, "lua_vibration_state_switch", sub_000FFC60, records_glue_lua_vibration_state_switch, RET_INT, records_writes_lua_vibration_state_switch },
    { 0x00100960u, "lua_records_switch", sub_00100960, records_glue_lua_records_switch, RET_INT, records_writes_lua_records_switch },
    { 0x001046D0u, "field_0_a0", sub_001046D0, leaves_glue_field_0_a0, RET_INT, leaves_writes_none },
    { 0x0003C350u, "construct_228b88", sub_0003C350, lists_glue_construct_228b88, RET_INT, leaves_writes_ecx_18 },
    { 0x0005AC90u, "init_six_pairs", sub_0005AC90, classes_glue_init_six_pairs, RET_INT, classes_writes_ecx_34 },
    { 0x00088430u, "construct_slots32", sub_00088430, lists_glue_construct_slots32, RET_INT, lists_writes_ecx_218 },
    { 0x000A9E60u, "construct_2302d0", sub_000A9E60, classes_glue_construct_2302d0, RET_INT, classes_writes_ecx_3c_b },
    { 0x000B73D0u, "construct_230e90", sub_000B73D0, nodes_glue_construct_230e90, RET_INT, nodes_writes_ecx_20b },
    { 0x000B8CE0u, "set_8_c", sub_000B8CE0, leaves_glue_set_8_c, RET_INT, leaves_writes_ecx_8_8 },
    { 0x00181490u, "construct_buffered_object", sub_00181490, objects_glue_construct_buffered_object, RET_INT, objects_writes_construct_buffered_object },
    { 0x000C6480u, "construct_2320c8", sub_000C6480, nodes_glue_construct_2320c8, RET_INT, leaves_writes_ecx_12c },
    { 0x000D1DC0u, "retarget_masked", sub_000D1DC0, timing_glue_retarget_masked, RET_INT, timing_writes_ecx_91c_a0 },
    { 0x000D9C00u, "table_250b28_at", sub_000D9C00, arrays_glue_table_250b28_at, RET_INT, leaves_writes_none },
    { 0x000DABA0u, "exchange_18", sub_000DABA0, leaves_glue_exchange_18, RET_INT, leaves_writes_ecx_18_4 },
    { 0x0010BC50u, "mat34_to_mat44", sub_0010BC50, geometry_glue_mat34_to_mat44, RET_INT, geometry_writes_ecx_40 },
    { 0x0010E490u, "pool_ccc_take", sub_0010E490, lists_glue_pool_ccc_take, RET_INT, lists_writes_pool_ccc_take },
    { 0x00113920u, "set_pair_0", sub_00113920, leaves_glue_set_pair_0, RET_INT, leaves_writes_ecx_8 },
    { 0x00114530u, "init_minus2_pair", sub_00114530, classes_glue_init_minus2_pair, RET_INT, leaves_writes_ecx_8 },
    { 0x00117420u, "list_erase_pooled", sub_00117420, lists_glue_list_erase_pooled, RET_INT, lists_writes_list_erase_pooled },
    { 0x0012FB20u, "lookup_paired_48", sub_0012FB20, arrays_glue_lookup_paired_48, RET_INT, leaves_writes_none },
    { 0x00165540u, "copy_construct_23a35c", sub_00165540, nodes_glue_copy_construct_23a35c, RET_INT, nodes_writes_copy_construct_23a35c },
    { 0x0016AEB0u, "reset_16aeb0", sub_0016AEB0, classes_glue_reset_16aeb0, RET_INT, classes_writes_ecx_24_35 },
    { 0x000381C0u, "construct_228a30_copy", sub_000381C0, classes_glue_construct_228a30_copy, RET_INT, classes_writes_ecx_1c },
    { 0x0003A410u, "construct_228a30", sub_0003A410, classes_glue_construct_228a30, RET_INT, leaves_writes_ecx_18b },
    { 0x00052F00u, "flag_4c_8_bit10", sub_00052F00, leaves_glue_flag_4c_8_bit10, RET_INT, leaves_writes_none },
    { 0x00059530u, "flags_10_update", sub_00059530, leaves_glue_flags_10_update, RET_INT, leaves_writes_ecx_10_4b },
    { 0x0005AEA0u, "array8_erase", sub_0005AEA0, arrays_glue_array8_erase, RET_INT, arrays_writes_array8_erase },
    { 0x000824D0u, "construct_22d5e8", sub_000824D0, classes_glue_construct_22d5e8, RET_INT, classes_writes_ecx_6c },
    { 0x00088590u, "rec16_24_flag", sub_00088590, lists_glue_event_queue_mark, RET_INT, lists_writes_event_queue_mark },
    { 0x0008B3A0u, "pools_3a40_init", sub_0008B3A0, lists_glue_fixed_pools_init, RET_INT, lists_writes_ecx_3a40_4c },
    { 0x00096930u, "bsearch_u32", sub_00096930, arrays_glue_bsearch_u32, RET_INT, leaves_writes_arg0_4 },
    { 0x00095700u, "sorted_words_find", sub_00095700, arrays_glue_sorted_words_find, RET_INT, leaves_writes_arg0_4 },
    { 0x00097C00u, "clear_34_37", sub_00097C00, leaves_glue_clear_34_37, RET_INT, leaves_writes_ecx_34_4 },
    { 0x00097BF0u, "set_flag_37", sub_00097BF0, leaves_glue_set_flag_37, RET_VOID, leaves_writes_ecx_34_4 },
    { 0x000B9660u, "first_nonzero_index", sub_000B9660, arrays_glue_first_nonzero_index, RET_INT, leaves_writes_none },
    { 0x000BB6E0u, "set_vec4_e0", sub_000BB6E0, leaves_glue_set_vec4_e0, RET_INT, leaves_writes_ecx_e0_16 },
    { 0x000D7610u, "exchange_250a5c_44", sub_000D7610, globals_glue_exchange_250a5c_44, RET_INT, globals_writes_exchange_250a5c_44 },
    { 0x000D81F0u, "global_250a9c_edge", sub_000D81F0, globals_glue_global_250a9c_edge, RET_INT, leaves_writes_none },
    { 0x000D94E0u, "teardown_23389c", sub_000D94E0, lists_glue_teardown_23389c, RET_INT, lists_writes_teardown_23389c },
    { 0x000E7930u, "class_234f9c_create_a", sub_000E7930, classes_glue_class_234f9c_create_a, RET_INT, classes_writes_class_234f9c_create },
    { 0x000F5AA0u, "class_234f9c_create_b", sub_000F5AA0, classes_glue_class_234f9c_create_b, RET_INT, classes_writes_class_234f9c_create },
    { 0x000E7810u, "construct_23417c", sub_000E7810, classes_glue_construct_23417c, RET_INT, classes_writes_ecx_1a },
    { 0x000E7830u, "destroy_23417c", sub_000E7830, classes_glue_destroy_23417c, RET_INT, classes_writes_destroy_23417c },
    { 0x000E50D0u, "delete_23417c", sub_000E50D0, classes_glue_delete_23417c, RET_INT, classes_writes_delete_23417c },
    { 0x000E6A50u, "drawn_state_copy", sub_000E6A50, classes_glue_drawn_state_copy, RET_INT, classes_writes_decline },
    { 0x000E22D0u, "skin_state_copy", sub_000E22D0, classes_glue_skin_state_copy, RET_INT, classes_writes_decline },
    { 0x000E6A70u, "drawn_state_delete", sub_000E6A70, classes_glue_drawn_state_delete, RET_INT, classes_writes_decline },
    { 0x000E1C40u, "skin_state_delete", sub_000E1C40, classes_glue_skin_state_delete, RET_INT, classes_writes_decline },
    { 0x000E0C90u, "class_2348f0_delete", sub_000E0C90, classes_glue_class_2348f0_delete, RET_INT, classes_writes_decline },
    { 0x000E97A0u, "destroy_234cbc", sub_000E97A0, classes_glue_destroy_234cbc, RET_INT, classes_writes_destroy_234cbc },
    { 0x000E9780u, "delete_234cbc", sub_000E9780, classes_glue_delete_234cbc, RET_INT, classes_writes_delete_234cbc },
    { 0x000FF110u, "record_248_has_8", sub_000FF110, records_glue_record_248_has_8, RET_INT, leaves_writes_none },
    { 0x000F8580u, "controllers_start", sub_000F8580, records_glue_controllers_start, RET_VOID, records_writes_decline },
    { 0x000FF430u, "controllers_open_close", sub_000FF430, records_glue_controllers_open_close, RET_VOID, records_writes_decline },
    { 0x001009B0u, "script_controller_connected", sub_001009B0, widgets_glue_script_controller_connected, RET_INT, widgets_writes_script_controller_read },
    { 0x00100A60u, "script_controller_button", sub_00100A60, widgets_glue_script_controller_button, RET_INT, widgets_writes_script_controller_read },
    { 0x00100AC0u, "script_controller_axis", sub_00100AC0, widgets_glue_script_controller_axis, RET_INT, widgets_writes_script_controller_read },
    { 0x00100B20u, "script_controller_motor", sub_00100B20, widgets_glue_script_controller_motor, RET_INT, widgets_writes_script_controller_motor },
    { 0x00100C10u, "script_controller_quiet", sub_00100C10, widgets_glue_script_controller_quiet, RET_INT, widgets_writes_script_controller_quiet },
    { 0x00100940u, "script_access_clear", sub_00100940, widgets_glue_script_access_clear, RET_INT, widgets_writes_script_access_clear },
    { 0x00100B80u, "script_access_set", sub_00100B80, widgets_glue_script_access_set, RET_INT, widgets_writes_script_access_set },
    { 0x00100BD0u, "script_access_get", sub_00100BD0, widgets_glue_script_access_get, RET_INT, widgets_writes_script_access_get },
    { 0x00163BA0u, "construct_23a1f8", sub_00163BA0, nodes_glue_construct_23a1f8, RET_INT, nodes_writes_construct_23a1f8 },
    { 0x0017BEC0u, "twiddle_table", sub_0017BEC0, geometry_glue_twiddle_table, RET_INT, geometry_writes_twiddle_table },
    { 0x00017EA0u, "clamp_17ea0", sub_00017EA0, geometry_glue_clamp_17ea0, RET_ST0, leaves_writes_none },
    { 0x0001E7E0u, "clear_bit2_entries", sub_0001E7E0, leaves_glue_clear_bit2_entries, RET_INT, leaves_writes_clear_bit2_entries },
    { 0x0004C0B0u, "construct_4c0b0", sub_0004C0B0, classes_glue_construct_4c0b0, RET_INT, classes_writes_ecx_54 },
    { 0x0004EC30u, "construct_owner_1d", sub_0004EC30, classes_glue_construct_owner_1d, RET_INT, classes_writes_ecx_1d },
    { 0x0004F590u, "float_30_34_or_default", sub_0004F590, leaves_glue_float_30_34_or_default, RET_ST0, leaves_writes_none },
    { 0x000508B0u, "flag_4c_8_bit0", sub_000508B0, leaves_glue_flag_4c_8_bit0, RET_INT, leaves_writes_none },
    { 0x00050920u, "flag_4c_8_bit2", sub_00050920, leaves_glue_flag_4c_8_bit2, RET_INT, leaves_writes_none },
    { 0x0005AC50u, "progress_60_58", sub_0005AC50, timing_glue_progress_60_58, RET_ST0, leaves_writes_none },
    { 0x0005AF90u, "level_set", sub_0005AF90, timing_glue_level_set, RET_VOID, timing_writes_level_set },
    { 0x0005B490u, "levels_allow", sub_0005B490, timing_glue_levels_allow, RET_VOID, timing_writes_level_set },
    { 0x0005B820u, "level_add", sub_0005B820, timing_glue_level_add, RET_VOID, timing_writes_level_add },
    { 0x0005B900u, "level_keeper_construct", sub_0005B900, timing_glue_level_keeper_construct, RET_INT, timing_writes_level_keeper_construct },
    { 0x0005B9A0u, "level_keeper_delete", sub_0005B9A0, timing_glue_level_keeper_delete, RET_INT, timing_writes_level_keeper_delete },
    { 0x0005B6F0u, "level_step", sub_0005B6F0, timing_glue_level_step, RET_VOID, timing_writes_decline },
    { 0x000598E0u, "power_store_step", sub_000598E0, timing_glue_power_store_step, RET_VOID, timing_writes_decline },
    { 0x0005AC70u, "set_14_18", sub_0005AC70, leaves_glue_set_14_18, RET_INT, leaves_writes_ecx_14_8 },
    { 0x0005AC80u, "set_1c_20", sub_0005AC80, leaves_glue_set_1c_20, RET_INT, leaves_writes_ecx_1c_8 },
    { 0x00063D90u, "broadcast_to_children", sub_00063D90, leaves_glue_broadcast_to_children, RET_INT, leaves_writes_broadcast_to_children },
    { 0x0006ACC0u, "active_44_of_2487a8", sub_0006ACC0, globals_glue_active_44_of_2487a8, RET_INT, leaves_writes_none },
    { 0x000899E0u, "construct_22e980", sub_000899E0, classes_glue_construct_22e980, RET_INT, leaves_writes_ecx_8 },
    { 0x0009D2B0u, "init_9d2b0", sub_0009D2B0, classes_glue_init_9d2b0, RET_INT, classes_writes_ecx_14 },
    { 0x000A6FA0u, "construct_vec3_tag", sub_000A6FA0, classes_glue_construct_vec3_tag, RET_INT, classes_writes_ecx_14 },
    { 0x000C0BE0u, "construct_231b98", sub_000C0BE0, nodes_glue_construct_231b98, RET_INT, leaves_writes_ecx_8 },
    { 0x000D8380u, "init_d8380", sub_000D8380, classes_glue_init_d8380, RET_INT, leaves_writes_ecx_18 },
    { 0x000D9B30u, "global_250b00_bit0", sub_000D9B30, globals_glue_global_250b00_bit0, RET_INT, globals_writes_global_250b00_30 },
    { 0x000D9B50u, "global_250b00_bit1", sub_000D9B50, globals_glue_global_250b00_bit1, RET_INT, globals_writes_global_250b00_30 },
    { 0x000D9BD0u, "global_250b00_byte34", sub_000D9BD0, globals_glue_global_250b00_byte34, RET_INT, globals_writes_global_250b00_34 },
    { 0x000DAB00u, "reset_233a40", sub_000DAB00, classes_glue_reset_233a40, RET_INT, classes_writes_ecx_1c },
    { 0x000F8230u, "select_285d18", sub_000F8230, globals_glue_select_285d18, RET_INT, globals_writes_select_285d18 },
    { 0x0010DA70u, "vertex_size_9", sub_0010DA70, vertex_glue_vertex_size_9, RET_INT, leaves_writes_none },
    { 0x00113EC0u, "max_4_8", sub_00113EC0, geometry_glue_max_4_8, RET_ST0, leaves_writes_none },
    { 0x00135E80u, "counter_28_next", sub_00135E80, timing_glue_counter_28_next, RET_INT, timing_writes_ecx_28_1 },
    { 0x00136170u, "construct_238094", sub_00136170, nodes_glue_construct_238094, RET_INT, nodes_writes_ecx_29 },
    { 0x0009F2F0u, "ignore_two_args", sub_0009F2F0, hooks_glue_ignore_two_args, RET_INT, hooks_writes_none },
    { 0x000D6B40u, "placed_matrix_set", sub_000D6B40, geometry_glue_placed_matrix_set, RET_INT, geometry_writes_placed_matrix },
    { 0x000E7BD0u, "bounded_body_update", sub_000E7BD0, geometry_glue_bounded_body_update, RET_INT, geometry_writes_bounded_body_update },
    { 0x0011EFB0u, "item_place", sub_0011EFB0, geometry_glue_item_place, RET_INT, geometry_writes_item_place },
    { 0x000E79F0u, "placeable_start", sub_000E79F0, geometry_glue_placeable_start, RET_INT, geometry_writes_placeable_start },
    { 0x0006E2F0u, "stored_compare", sub_0006E2F0, small_glue_stored_compare, RET_INT, leaves_writes_none },
    { 0x000EBAD0u, "qword_array_erase", sub_000EBAD0, containers_glue_qword_array_erase, RET_INT, containers_writes_qword_array_erase },
    { 0x000FDE20u, "queue_push_tracked", sub_000FDE20, lists_glue_queue_push_tracked, RET_VOID, lists_writes_queue_push_tracked },
    { 0x000F86C0u, "front_end_step", sub_000F86C0, lists_glue_front_end_step, RET_VOID, lod_writes_decline },
    { 0x000FDAC0u, "queue_deliver_all", sub_000FDAC0, lists_glue_queue_deliver_all, RET_VOID, objects_writes_decline },
    { 0x000FFE50u, "control_state_tell", sub_000FFE50, lists_glue_control_state_tell, RET_VOID, lists_writes_decline },
    { 0x000FFD90u, "control_focus_delete", sub_000FFD90, lists_glue_control_focus_delete, RET_VOID, lists_writes_decline },
    { 0x000FDEC0u, "attached_object_change", sub_000FDEC0, lists_glue_attached_object_change, RET_VOID, lists_writes_attached_object_change },
    { 0x0006B470u, "record_list_create", sub_0006B470, lists_glue_record_list_create, RET_INT, lists_writes_record_list_create },
    { 0x0006B650u, "record_list_destroy", sub_0006B650, lists_glue_record_list_destroy, RET_VOID, lists_writes_record_list_destroy },
    { 0x0006B410u, "record_ring_insert", sub_0006B410, lists_glue_record_ring_insert, RET_INT, lists_writes_record_ring_insert },
    { 0x000F9F90u, "callback_list_append", sub_000F9F90, lists_glue_callback_list_append, RET_INT, lists_writes_callback_list_append },
    { 0x000F8C40u, "callback_list_remove", sub_000F8C40, lists_glue_callback_list_remove, RET_VOID, lists_writes_callback_list_remove },
    { 0x000FAE50u, "keyed_record_get", sub_000FAE50, lists_glue_keyed_record_get, RET_INT, lists_writes_keyed_record_get },
    { 0x0001E820u, "value_key_table_lookup", sub_0001E820, arrays_glue_value_key_table_lookup, RET_INT, arrays_writes_value_key_table_lookup },
    { 0x00042BF0u, "entries_amount_total", sub_00042BF0, arrays_glue_entries_amount_total, RET_ST0, leaves_writes_none },
    { 0x0008A5B0u, "keyed_entry12_find", sub_0008A5B0, arrays_glue_keyed_entry12_find, RET_INT, leaves_writes_arg0_4 },
    { 0x000E1660u, "view_project_point", sub_000E1660, view_glue_project_point, RET_INT, view_writes_project_point },
    { 0x0005FA40u, "segment_bar_step", sub_0005FA40, view_glue_segment_bar_step, RET_VOID, view_writes_segment_bar_step },
    { 0x00061D90u, "marker_put_over", sub_00061D90, view_glue_marker_put_over, RET_VOID, view_writes_decline },
    { 0x00063000u, "hud_present_reticle", sub_00063000, view_glue_hud_present_reticle, RET_INT, view_writes_nothing },
    { 0x00063090u, "hud_present_prompt", sub_00063090, view_glue_hud_present_prompt, RET_INT, view_writes_decline },
    { 0x00061AB0u, "hud_targets_put_away", sub_00061AB0, view_glue_hud_targets_put_away, RET_VOID, view_writes_decline },
    { 0x00060CA0u, "round_map_draw_marks", sub_00060CA0, view_glue_round_map_draw_marks, RET_VOID, view_writes_decline },
    { 0x0006F440u, "hud_condition_shows", sub_0006F440, view_glue_hud_condition_shows, RET_INT, view_writes_nothing },
    { 0x000E9920u, "camera_view_setup", sub_000E9920, camera_glue_view_setup, RET_VOID, camera_writes_view_setup },
    { 0x000F5790u, "lens_aim_node", sub_000F5790, camera_glue_lens_aim_node, RET_INT, camera_writes_lens_aim_node },
    { 0x000F5700u, "lens_load", sub_000F5700, camera_glue_lens_load, RET_VOID, camera_writes_decline },
    { 0x001133E0u, "camera_effects_apply", sub_001133E0, camera_glue_effects_apply, RET_VOID, camera_writes_decline },
    { 0x00111720u, "managed_camera_construct", sub_00111720, camera_glue_managed_camera_construct, RET_INT, camera_writes_decline },
    { 0x001138E0u, "camera_effect_add", sub_001138E0, camera_glue_effect_add, RET_INT, camera_writes_effect_add },
    { 0x00113750u, "camera_manager_message", sub_00113750, camera_glue_manager_message, RET_VOID, camera_writes_decline },
    { 0x00113200u, "camera_stop_being_current", sub_00113200, camera_glue_stop_being_current, RET_VOID, camera_writes_stop_being_current },
    { 0x001136A0u, "camera_add", sub_001136A0, camera_glue_add, RET_VOID, camera_writes_decline },
    { 0x00113620u, "camera_manager_destroy", sub_00113620, camera_glue_manager_destroy, RET_VOID, camera_writes_decline },
    { 0x001135A0u, "camera_manager_construct", sub_001135A0, camera_glue_manager_construct, RET_INT, camera_writes_decline },
    { 0x00113450u, "camera_functions_register", sub_00113450, camera_glue_functions_register, RET_VOID, camera_writes_decline },
    { 0x00112EB0u, "lua_camera_get_current", sub_00112EB0, camera_glue_lua_get_current, RET_INT, camera_writes_decline },
    { 0x00113050u, "lua_camera_set_param", sub_00113050, camera_glue_lua_set_param, RET_INT, camera_writes_decline },
    { 0x00113290u, "lua_camera_attach", sub_00113290, camera_glue_lua_attach, RET_INT, camera_writes_decline },
    { 0x0004C920u, "camera_state_machine_step", sub_0004C920, camera_follow_glue_state_step, RET_VOID, camera_follow_writes_decline },
    { 0x0004BFC0u, "common_camera_construct", sub_0004BFC0, camera_follow_glue_common_camera_construct, RET_INT, camera_follow_writes_decline },
    { 0x0004CA10u, "camera_set_param", sub_0004CA10, camera_follow_glue_set_param, RET_VOID, camera_follow_writes_decline },
    { 0x0009F490u, "noted_states_step", sub_0009F490, camera_follow_glue_noted_states_step, RET_VOID, camera_follow_writes_decline },
    { 0x0009F4C0u, "noted_states_construct", sub_0009F4C0, camera_follow_glue_noted_states_construct, RET_INT, camera_follow_writes_noted_states_construct },
    { 0x0009F450u, "noted_states_message", sub_0009F450, camera_follow_glue_noted_states_message, RET_VOID, camera_follow_writes_decline },
    { 0x0004CBE0u, "camera_state_ask", sub_0004CBE0, camera_follow_glue_state_ask, RET_VOID, camera_follow_writes_state_ask },
    { 0x00080880u, "player_focus", sub_00080880, camera_follow_glue_player_focus, RET_VOID, camera_follow_writes_decline },
    { 0x0008FE60u, "trailing_camera_snap", sub_0008FE60, camera_follow_glue_trailing_camera_snap, RET_VOID, camera_follow_writes_decline },
    { 0x0004C310u, "camera_target_snap", sub_0004C310, camera_follow_glue_target_snap, RET_VOID, camera_follow_writes_target },
    { 0x0004CC50u, "camera_restart", sub_0004CC50, camera_follow_glue_restart, RET_VOID, camera_follow_writes_restart },
    { 0x0004C9C0u, "camera_message", sub_0004C9C0, camera_follow_glue_message, RET_VOID, camera_follow_writes_decline },
    { 0x00083840u, "stateful_object_message", sub_00083840, camera_follow_glue_stateful_object_message, RET_VOID, camera_follow_writes_decline },
    { 0x00081860u, "player_is_slow", sub_00081860, camera_follow_glue_player_is_slow, RET_AL, camera_follow_writes_none },
    { 0x0005C030u, "spring_near_target", sub_0005C030, camera_follow_glue_spring_near, RET_INT, camera_follow_writes_spring_near },
    { 0x00109810u, "object_part_flag_4", sub_00109810, camera_follow_glue_object_part_flag_4, RET_INT, camera_follow_writes_none },
    { 0x0004DCB0u, "as_kind_177f1145", sub_0004DCB0, camera_follow_glue_as_kind_177f1145, RET_INT, camera_follow_writes_none },
    { 0x0004DCD0u, "as_kind_f90e4ace", sub_0004DCD0, camera_follow_glue_as_kind_f90e4ace, RET_INT, camera_follow_writes_none },
    { 0x0004C710u, "camera_reach_step", sub_0004C710, camera_follow_glue_reach_step, RET_VOID, camera_follow_writes_decline },
    { 0x0004CF60u, "camera_place", sub_0004CF60, camera_follow_glue_place, RET_VOID, camera_follow_writes_place },
    { 0x0004C4B0u, "camera_settings_step", sub_0004C4B0, camera_follow_glue_settings_step, RET_VOID, camera_follow_writes_camera },
    { 0x0004E390u, "camera_control_stick_step", sub_0004E390, camera_follow_glue_stick_step, RET_VOID, camera_follow_writes_control },
    { 0x0004DB40u, "camera_control_target_note", sub_0004DB40, camera_follow_glue_target_note, RET_VOID, camera_follow_writes_control_and_argument },
    { 0x0004DFA0u, "camera_control_target_find", sub_0004DFA0, camera_follow_glue_target_find, RET_INT, camera_follow_writes_none },
    { 0x0004E6A0u, "camera_control_target_follow", sub_0004E6A0, camera_follow_glue_target_follow, RET_VOID, camera_follow_writes_control_and_argument },
    { 0x0004E960u, "camera_control_step", sub_0004E960, camera_follow_glue_control_step, RET_VOID, camera_follow_writes_control_step },
    { 0x0007D570u, "camera_volume_place", sub_0007D570, camera_follow_glue_volume_place, RET_VOID, camera_follow_writes_decline },
    { 0x00129E40u, "volume_nearest_contact", sub_00129E40, camera_follow_glue_volume_nearest_contact, RET_AL, camera_follow_writes_decline },
    { 0x0007D520u, "volume_nearest", sub_0007D520, camera_follow_glue_volume_nearest, RET_AL, camera_follow_writes_decline },
    { 0x0004D140u, "camera_common_step", sub_0004D140, camera_follow_glue_common_step, RET_VOID, camera_follow_writes_decline },
    { 0x0004DAC0u, "camera_control_reset", sub_0004DAC0, camera_follow_glue_control_reset, RET_VOID, camera_follow_writes_control },
    { 0x0004EAB0u, "camera_state_follow", sub_0004EAB0, camera_follow_glue_state_follow, RET_VOID, camera_follow_writes_decline },
    { 0x0007B7C0u, "camera_start_pose", sub_0007B7C0, camera_follow_glue_start_pose, RET_VOID, camera_follow_writes_start_pose },
    { 0x0007D0B0u, "machine_camera_construct", sub_0007D0B0, camera_follow_glue_machine_camera_construct, RET_INT, camera_follow_writes_decline },
    { 0x0007B610u, "subject_camera_construct", sub_0007B610, camera_follow_glue_subject_camera_construct, RET_INT, camera_follow_writes_decline },
    { 0x000900F0u, "other_camera_start", sub_000900F0, camera_follow_glue_other_camera_start, RET_VOID, camera_follow_writes_decline },
    { 0x0004DCF0u, "camera_state_initial", sub_0004DCF0, camera_follow_glue_state_initial, RET_VOID, camera_follow_writes_restart },
    { 0x0007DDB0u, "player_heading", sub_0007DDB0, camera_follow_glue_player_heading, RET_ST0, camera_follow_writes_none },
    { 0x0007E5F0u, "player_mode_flag_4", sub_0007E5F0, camera_follow_glue_player_mode_flag_4, RET_INT, camera_follow_writes_none },
    { 0x0004D340u, "camera_state_sunk", sub_0004D340, camera_follow_glue_state_sunk, RET_VOID, camera_follow_writes_decline },
    { 0x00034F30u, "angle_positive", sub_00034F30, camera_follow_glue_angle_positive, RET_ST0, camera_follow_writes_none },
    { 0x0004D810u, "camera_state_focus_2", sub_0004D810, camera_follow_glue_state_focus_2, RET_VOID, camera_follow_writes_decline },
    { 0x0004D650u, "camera_state_focus", sub_0004D650, camera_follow_glue_state_focus, RET_VOID, camera_follow_writes_decline },
    { 0x0004D9B0u, "camera_state_return", sub_0004D9B0, camera_follow_glue_state_return, RET_VOID, camera_follow_writes_decline },
    { 0x0004BF90u, "camera_look_at_set", sub_0004BF90, camera_follow_glue_look_at_set, RET_VOID, camera_follow_writes_look_at_set },
    { 0x0004C120u, "point_springs_step", sub_0004C120, camera_follow_glue_point_springs_step, RET_VOID, camera_follow_writes_point_springs },
    { 0x0004E090u, "camera_state_watch", sub_0004E090, camera_follow_glue_state_watch, RET_VOID, camera_follow_writes_decline },
    { 0x000F9350u, "pair_set_sync_direction", sub_000F9350, containers_glue_pair_set_sync_direction, RET_VOID, containers_writes_pair_set_sync_direction },
    { 0x00061E10u, "state_sync_pairs", sub_00061E10, containers_glue_state_sync_pairs, RET_VOID, containers_writes_pair_set_sync_direction },
    { 0x00061F50u, "owner_state_set", sub_00061F50, containers_glue_owner_state_set, RET_VOID, objects_writes_decline },
    { 0x00062240u, "owner_state_ask_2", sub_00062240, containers_glue_owner_state_ask_2, RET_VOID, objects_writes_decline },
    { 0x00062030u, "owner_state_ask_2_or_0", sub_00062030, containers_glue_owner_state_ask_2_or_0, RET_VOID, objects_writes_decline },
    { 0x00062020u, "owner_state_ask_1", sub_00062020, containers_glue_owner_state_ask_1, RET_VOID, objects_writes_decline },
    { 0x00061FE0u, "owner_state_ask_1_or_5", sub_00061FE0, containers_glue_owner_state_ask_1_or_5, RET_VOID, objects_writes_decline },
    { 0x00061FB0u, "owner_state_ask_4", sub_00061FB0, containers_glue_owner_state_ask_4, RET_VOID, objects_writes_decline },
    { 0x00061F30u, "owner_state_message", sub_00061F30, containers_glue_owner_state_message, RET_INT, objects_writes_decline },
    { 0x000CE830u, "probe_table_value", sub_000CE830, containers_glue_probe_table_value, RET_INT, containers_writes_arg0_dword },
    { 0x000E6020u, "owner_set_ready_value", sub_000E6020, handles_glue_owner_set_ready_value, RET_INT, handles_writes_owner_set_ready_value },
    { 0x000F0580u, "owner_list_set_ready_value", sub_000F0580, handles_glue_owner_list_set_ready_value, RET_INT, handles_writes_owner_list_set_ready_value },
    { 0x000F0600u, "owner_list_textures_ask", sub_000F0600, handles_glue_owner_list_textures_ask, RET_VOID, handles_writes_decline },
    { 0x000F0660u, "optional_owner_list_set_ready_value", sub_000F0660, handles_glue_optional_owner_list_set_ready_value, RET_INT, handles_writes_optional_owner_list_set_ready_value },
    { 0x000F0D10u, "mesh_owners_ready", sub_000F0D10, handles_glue_mesh_owners_ready, RET_INT, handles_writes_mesh_owners_ready },
    { 0x000F0DD0u, "mesh_textures_ask", sub_000F0DD0, handles_glue_mesh_textures_ask, RET_VOID, handles_writes_decline },
    { 0x000E6E20u, "patch_owners_ready", sub_000E6E20, handles_glue_patch_owners_ready, RET_INT, handles_writes_patch_owners_ready },
    { 0x000E6ED0u, "patch_textures_ask", sub_000E6ED0, handles_glue_patch_textures_ask, RET_VOID, handles_writes_decline },
    { 0x0007E570u, "controller_query", sub_0007E570, abilities_glue_controller_query, RET_INT, leaves_writes_none },
    { 0x000FEFB0u, "controllers_make", sub_000FEFB0, lists_glue_controllers_make, RET_VOID, lod_writes_decline },
    { 0x000FEF00u, "record_by_key", sub_000FEF00, lists_glue_record_by_key, RET_INT, leaves_writes_none },
    { 0x0011E430u, "pool_move_first", sub_0011E430, classes_glue_pool_move_first, RET_INT, classes_writes_pool_move_first },
    { 0x0005BDE0u, "smoothed_value_set", sub_0005BDE0, geometry_glue_smoothed_value_set, RET_INT, geometry_writes_smoothed_value_set },
    { 0x00167EA0u, "triangle_basis_matrix", sub_00167EA0, matrix_glue_triangle_basis_matrix, RET_INT, matrix_writes_triangle_basis_matrix },
    { 0x00167AB0u, "segment_closest_point", sub_00167AB0, matrix_glue_segment_closest_point, RET_INT, matrix_writes_segment_closest_point },
    { 0x000162A0u, "vec4_conjugate_over_length_sq", sub_000162A0, vecmath_glue_vec4_conjugate_over_length_sq, RET_VOID, vecmath_writes_vec4_parts },
    { 0x001A7800u, "pair_record_build", sub_001A7800, view_glue_pair_record_build, RET_INT, view_writes_pair_record_build },
    { 0x001A8050u, "pair_record_weighted", sub_001A8050, view_glue_pair_record_weighted, RET_INT, view_writes_pair_record_weighted },
    { 0x0016B350u, "mode_mix_vector", sub_0016B350, view_glue_mode_mix_vector, RET_INT, view_writes_mode_mix_vector },
    { 0x00171E80u, "plane_narrow_interval", sub_00171E80, matrix_glue_plane_narrow_interval, RET_INT, matrix_writes_plane_narrow_interval },
    { 0x001A8760u, "point_behind_plane", sub_001A8760, matrix_glue_point_behind_plane, RET_INT, matrix_writes_point_behind_plane },
    { 0x00121CF0u, "entry_list_sort_ascending", sub_00121CF0, lists_glue_entry_list_sort_ascending, RET_VOID, lists_writes_entry_list_sort_ascending },
    { 0x000C8400u, "sphere_mass_properties", sub_000C8400, matrix_glue_sphere_mass_properties, RET_INT, matrix_writes_sphere_mass_properties },
    { 0x000C8540u, "inertia_remove_point_mass", sub_000C8540, matrix_glue_inertia_remove_point_mass, RET_INT, matrix_writes_inertia_add_point_mass },
    { 0x000C85E0u, "inertia_add_point_mass", sub_000C85E0, matrix_glue_inertia_add_point_mass, RET_INT, matrix_writes_inertia_add_point_mass },
    { 0x000C8E20u, "solids_combine", sub_000C8E20, matrix_glue_solids_combine, RET_INT, matrix_writes_solids_combine },
    { 0x000CCF10u, "pack_four_12bit", sub_000CCF10, vecmath_glue_pack_four_12bit, RET_INT, vecmath_writes_pack_four_12bit },
    { 0x001A3400u, "colour_ramp_fill", sub_001A3400, vecmath_glue_colour_ramp_fill, RET_VOID, vecmath_writes_colour_ramp_fill },
    { 0x001A3500u, "colour_ramp_construct", sub_001A3500, vecmath_glue_colour_ramp_construct, RET_INT, vecmath_writes_colour_ramp_construct },
    { 0x000B0C40u, "probe_closeness_score", sub_000B0C40, vecmath_glue_probe_closeness_score, RET_ST0, vecmath_writes_probe_closeness_score },
    { 0x001708C0u, "hull_nearest_face", sub_001708C0, hull_glue_nearest_face, RET_INT, small_writes_none },
    { 0x001721D0u, "hull_walk", sub_001721D0, hull_glue_walk, RET_INT, hull_writes_walk },
    { 0x000D7AA0u, "quat_from_rotation_matrix_sse", sub_000D7AA0, matrix_glue_quat_from_rotation_matrix_sse, RET_VOID, matrix_writes_quat_from_rotation_matrix },
    { 0x000D71B0u, "sphere_merge", sub_000D71B0, vecmath_glue_sphere_merge, RET_INT, vecmath_writes_sphere_merge },
    { 0x00012080u, "float_20", sub_00012080, small_glue_float_20, RET_ST0, small_writes_none },
    { 0x00012000u, "float_6c_scaled", sub_00012000, small_glue_float_6c_scaled, RET_ST0, small_writes_none },
    { 0x00043430u, "game_one", sub_00043430, small_glue_game_one, RET_ST0, small_writes_none },
    { 0x00043410u, "linked_float_43410", sub_00043410, small_glue_linked_float_43410, RET_ST0, small_writes_none },
    { 0x00042630u, "part_address_34", sub_00042630, small_glue_part_address_34, RET_INT, small_writes_none },
    { 0x00042640u, "part_float_54", sub_00042640, small_glue_part_float_54, RET_ST0, small_writes_none },
    { 0x00052050u, "mover_float_2a0", sub_00052050, small_glue_mover_float_2a0, RET_ST0, small_writes_none },
    { 0x000B80F0u, "sphere_bounds", sub_000B80F0, matrix_glue_sphere_bounds, RET_INT, matrix_writes_sphere_bounds },
    { 0x000C0900u, "body_set_position", sub_000C0900, matrix_glue_body_set_position, RET_INT, matrix_writes_body_set_position },
    { 0x000C09A0u, "body_set_orientation", sub_000C09A0, matrix_glue_body_set_orientation, RET_INT, matrix_writes_body_set_orientation },
    { 0x000C0950u, "body_set_translation", sub_000C0950, matrix_glue_body_set_translation, RET_INT, matrix_writes_body_set_translation },
    { 0x00011B10u, "set_position_in_world", sub_00011B10, small_glue_set_position_in_world, RET_VOID, small_writes_set_position_in_world },
    { 0x000F3010u, "contact_apply", sub_000F3010, contact_glue_apply, RET_INT, contact_writes_apply },
    { 0x0005D910u, "contact_tell_side", sub_0005D910, contact_glue_tell_side, RET_VOID, contact_writes_tell_side },
    { 0x0005E2E0u, "contact_tell_both_asking", sub_0005E2E0, contact_glue_contact_tell_both_asking, RET_VOID, contact_writes_decline },
    { 0x0005E360u, "contact_tell_both", sub_0005E360, contact_glue_contact_tell_both, RET_VOID, contact_writes_decline },
    { 0x0005E150u, "bodies_ask_contacts", sub_0005E150, contact_glue_bodies_ask_contacts, RET_VOID, contact_writes_decline },
    { 0x0005E100u, "bodies_take", sub_0005E100, contact_glue_bodies_take, RET_VOID, contact_writes_decline },
    { 0x00134810u, "contact_relative_speed", sub_00134810, contact_glue_relative_speed, RET_VOID, contact_writes_relative_speed },
    { 0x0007D660u, "contact_array_open_gap", sub_0007D660, contact_glue_array_open_gap, RET_VOID, contact_writes_array_open_gap },
    { 0x00133FB0u, "contact_array_close_gap", sub_00133FB0, contact_glue_array_close_gap, RET_INT, contact_writes_array_close_gap },
    { 0x0005E060u, "listener_flush", sub_0005E060, contact_glue_listener_flush, RET_VOID, contact_writes_decline },
    { 0x0005E430u, "listener_tell_later", sub_0005E430, contact_glue_listener_tell_later, RET_VOID, contact_writes_decline },
    { 0x00063BF0u, "touch_list_try", sub_00063BF0, contact_glue_touch_list_try, RET_VOID, contact_writes_decline },
    { 0x00064380u, "touch_chain_try", sub_00064380, contact_glue_touch_chain_try, RET_VOID, contact_writes_decline },
    { 0x00064DA0u, "touch_world_try", sub_00064DA0, contact_glue_touch_world_try, RET_VOID, contact_writes_decline },
    { 0x00064020u, "view_sweep_follow_camera", sub_00064020, contact_glue_view_sweep_follow_camera, RET_VOID, contact_writes_view_sweep_follow_camera },
    { 0x00063A70u, "view_sweep_choose_kinds", sub_00063A70, contact_glue_view_sweep_choose_kinds, RET_VOID, contact_writes_view_sweep_choose_kinds },
    { 0x00065B50u, "view_sweep_touch", sub_00065B50, contact_glue_view_sweep_touch, RET_VOID, contact_writes_decline },
    { 0x0005DD10u, "contact_exchange", sub_0005DD10, contact_glue_contact_exchange, RET_VOID, contact_writes_decline },
    { 0x001088D0u, "contact_send", sub_001088D0, contact_glue_send, RET_VOID, contact_writes_send },
    { 0x0007ECF0u, "player_show_contact", sub_0007ECF0, contact_glue_player_show_contact, RET_VOID, contact_writes_decline },
    { 0x000876C0u, "prop_show_contact", sub_000876C0, contact_glue_prop_show_contact, RET_VOID, contact_writes_decline },
    { 0x00087770u, "prop_contact_ended", sub_00087770, contact_glue_prop_contact_ended, RET_VOID, contact_writes_decline },
    { 0x001098E0u, "hit_object_clear", sub_001098E0, contact_glue_hit_object_clear, RET_VOID, contact_writes_hit_object_clear },
    { 0x00109870u, "hit_object_take", sub_00109870, contact_glue_hit_object_take, RET_VOID, contact_writes_hit_object_take },
    { 0x001685B0u, "manifold_has_point", sub_001685B0, contact_glue_manifold_has_point, RET_INT, contact_writes_manifold_has_point },
    { 0x0012BBB0u, "walk_look_at_surfaces", sub_0012BBB0, contact_glue_walk_look_at_surfaces, RET_VOID, contact_writes_walk_look_at_surfaces },
    { 0x000C0270u, "box_phantom_set_bounds", sub_000C0270, contact_glue_box_phantom_set_bounds, RET_VOID, contact_writes_decline },
    { 0x000C0350u, "box_phantom_cast_ray", sub_000C0350, contact_glue_box_phantom_cast_ray, RET_VOID, contact_writes_decline },
    { 0x000C61E0u, "overlap_ended", sub_000C61E0, contact_glue_overlap_ended, RET_VOID, contact_writes_decline },
    { 0x000C6160u, "overlap_begun", sub_000C6160, contact_glue_overlap_begun, RET_VOID, contact_writes_decline },
    { 0x000C44E0u, "sleep_group_step", sub_000C44E0, contact_glue_sleep_group_step, RET_INT, contact_writes_sleep_group_step },
    { 0x000C5D50u, "group_tell_woke", sub_000C5D50, contact_glue_group_tell_woke, RET_VOID, contact_writes_decline },
    { 0x000C5E30u, "group_tell_asleep", sub_000C5E30, contact_glue_group_tell_asleep, RET_VOID, contact_writes_decline },
    { 0x001320A0u, "simulation_step", sub_001320A0, contact_glue_simulation_step, RET_VOID, contact_writes_decline },
    { 0x000C5410u, "step_pairs_collide", sub_000C5410, contact_glue_step_pairs_collide, RET_VOID, contact_writes_decline },
    { 0x000BB970u, "shared_object_list_drop", sub_000BB970, contact_glue_shared_object_list_drop, RET_VOID, contact_writes_decline },
    { 0x000BDF70u, "step_pairs_merge", sub_000BDF70, contact_glue_step_pairs_merge, RET_VOID, contact_writes_step_pairs_merge },
    { 0x000BD600u, "world_action_add", sub_000BD600, contact_glue_world_action_add, RET_INT, contact_writes_decline },
    { 0x000BC780u, "world_constraint_add", sub_000BC780, contact_glue_world_constraint_add, RET_INT, contact_writes_decline },
    { 0x000BC110u, "world_constraint_take_out", sub_000BC110, contact_glue_world_constraint_take_out, RET_INT, contact_writes_decline },
    { 0x000BC040u, "world_body_take_out", sub_000BC040, contact_glue_world_body_take_out, RET_VOID, contact_writes_decline },
    { 0x000BAF70u, "body_activate", sub_000BAF70, contact_glue_body_activate, RET_VOID, contact_writes_decline },
    { 0x000B9010u, "block_table_object_destroy", sub_000B9010, contact_glue_block_table_object_destroy, RET_VOID, contact_writes_decline },
    { 0x000B90C0u, "block_table_object_make", sub_000B90C0, contact_glue_block_table_object_make, RET_INT, contact_writes_decline },
    { 0x000B9D40u, "text_print", sub_000B9D40, contact_glue_text_print, RET_VOID, contact_writes_decline },
    { 0x000BA160u, "body_set_turning", sub_000BA160, contact_glue_body_set_turning, RET_VOID, contact_writes_decline },
    { 0x000BA240u, "body_set_sleeper", sub_000BA240, contact_glue_body_set_sleeper, RET_VOID, contact_writes_decline },
    { 0x000BA4F0u, "engine_motion_make", sub_000BA4F0, contact_glue_engine_motion_make, RET_INT, contact_writes_decline },
    { 0x000BB290u, "engine_thing_destroy", sub_000BB290, contact_glue_engine_thing_destroy, RET_VOID, contact_writes_decline },
    { 0x000BBA40u, "world_cast", sub_000BBA40, contact_glue_world_cast, RET_INT, contact_writes_decline },
    { 0x000BBDA0u, "shape_part_delete", sub_000BBDA0, contact_glue_shape_part_delete, RET_INT, contact_writes_decline },
    { 0x000BBDD0u, "world_set_up_meetings", sub_000BBDD0, contact_glue_world_set_up_meetings, RET_VOID, contact_writes_decline },
    { 0x000BCEE0u, "overlap_listener_note", sub_000BCEE0, contact_glue_overlap_listener_note, RET_VOID, contact_writes_decline },
    { 0x000BD700u, "world_add_phantom", sub_000BD700, contact_glue_world_add_phantom, RET_INT, contact_writes_decline },
    { 0x000BD830u, "world_remove_phantom", sub_000BD830, contact_glue_world_remove_phantom, RET_VOID, contact_writes_decline },
    { 0x000BD950u, "world_split_groups", sub_000BD950, contact_glue_world_split_groups, RET_VOID, contact_writes_decline },
    { 0x000BE260u, "world_join_groups", sub_000BE260, contact_glue_world_join_groups, RET_INT, contact_writes_decline },
    { 0x000BF900u, "world_set_filter", sub_000BF900, contact_glue_world_set_filter, RET_VOID, contact_writes_decline },
    { 0x000C4D50u, "group_change_pairs", sub_000C4D50, contact_glue_group_change_pairs, RET_VOID, contact_writes_decline },
    { 0x000C6500u, "contact_pair_add_point", sub_000C6500, contact_glue_contact_pair_add_point, RET_INT, contact_writes_decline },
    { 0x000C6800u, "contact_pair_remove_point", sub_000C6800, contact_glue_contact_pair_remove_point, RET_VOID, contact_writes_decline },
    { 0x000C6D40u, "contact_pair_make", sub_000C6D40, contact_glue_contact_pair_make, RET_INT, contact_writes_decline },
    { 0x000C71B0u, "phantom_move", sub_000C71B0, contact_glue_phantom_move, RET_VOID, contact_writes_decline },
    { 0x000C7370u, "sleeper_settings_construct", sub_000C7370, contact_glue_sleeper_settings_construct, RET_INT, contact_writes_sleeper_settings_construct },
    { 0x000C74A0u, "constraints_solve", sub_000C74A0, contact_glue_constraints_solve, RET_VOID, contact_writes_decline },
    { 0x000C7D40u, "constraint_destroy", sub_000C7D40, contact_glue_constraint_destroy, RET_VOID, contact_writes_decline },
    { 0x001246A0u, "entity_add_torque", sub_001246A0, contact_glue_entity_add_torque, RET_VOID, contact_writes_decline },
    { 0x00126150u, "entity_add_impulse", sub_00126150, contact_glue_entity_add_impulse, RET_VOID, contact_writes_decline },
    { 0x0012BFC0u, "entity_set_position", sub_0012BFC0, contact_glue_entity_set_position, RET_VOID, contact_writes_decline },
    { 0x0012C010u, "entity_set_orientation", sub_0012C010, contact_glue_entity_set_orientation, RET_VOID, contact_writes_decline },
    { 0x0012C670u, "entity_add_force", sub_0012C670, contact_glue_entity_add_force, RET_VOID, contact_writes_decline },
    { 0x000C6470u, "pair_taker_leave", sub_000C6470, contact_glue_pair_taker_leave, RET_VOID, contact_writes_decline },
    { 0x000C3A90u, "island_constraint_left", sub_000C3A90, contact_glue_island_constraint_left, RET_VOID, contact_writes_decline },
    { 0x000C3B20u, "island_pair_left", sub_000C3B20, contact_glue_island_pair_left, RET_VOID, contact_writes_decline },
    { 0x000C4750u, "island_pair_entered", sub_000C4750, contact_glue_island_pair_entered, RET_VOID, contact_writes_decline },
    { 0x000C7870u, "contact_point_remove", sub_000C7870, contact_glue_contact_point_remove, RET_VOID, contact_writes_decline },
    { 0x000C68F0u, "body_contact_take_points", sub_000C68F0, contact_glue_body_contact_take_points, RET_VOID, contact_writes_decline },
    { 0x000C5530u, "island_find_joins", sub_000C5530, contact_glue_island_find_joins, RET_VOID, contact_writes_decline },
    { 0x000C2730u, "motion_set_mass", sub_000C2730, contact_glue_motion_set_mass, RET_INT, contact_writes_motion_set_mass },
    { 0x000C2770u, "motion_add_force", sub_000C2770, contact_glue_motion_add_force, RET_INT, contact_writes_motion_force },
    { 0x000C0AC0u, "motion_apply_impulse", sub_000C0AC0, contact_glue_motion_apply_impulse, RET_INT, contact_writes_motion_velocity },
    { 0x000BA130u, "body_mass", sub_000BA130, contact_glue_body_mass, RET_ST0, contact_writes_none },
    { 0x001329E0u, "entity_body_release", sub_001329E0, contact_glue_entity_body_release, RET_VOID, contact_writes_decline },
    { 0x00124870u, "stand_in_set_mass", sub_00124870, contact_glue_stand_in_set_mass, RET_VOID, contact_writes_decline },
    { 0x00124820u, "stand_in_drop_bodies", sub_00124820, contact_glue_stand_in_drop_bodies, RET_VOID, contact_writes_decline },
    { 0x00124EE0u, "stand_in_destroy", sub_00124EE0, contact_glue_stand_in_destroy, RET_VOID, contact_writes_decline },
    { 0x00124A70u, "stand_in_set_filter_group", sub_00124A70, contact_glue_stand_in_set_filter_group, RET_VOID, contact_writes_decline },
    { 0x00124AA0u, "stand_in_set_attribute", sub_00124AA0, contact_glue_stand_in_set_attribute, RET_VOID, contact_writes_decline },
    { 0x00124B30u, "stand_in_set_attribute_2", sub_00124B30, contact_glue_stand_in_set_attribute_2, RET_VOID, contact_writes_decline },
    { 0x00125020u, "stand_in_set_velocity", sub_00125020, contact_glue_stand_in_set_velocity, RET_VOID, contact_writes_decline },
    { 0x00128A40u, "box_body_destroy", sub_00128A40, contact_glue_box_body_destroy, RET_VOID, contact_writes_decline },
    { 0x00128A90u, "box_body_shape", sub_00128A90, contact_glue_box_body_shape, RET_INT, contact_writes_box_body_shape },
    { 0x00128DE0u, "phantom_body_touches", sub_00128DE0, contact_glue_phantom_body_touches, RET_AL, contact_writes_decline },
    { 0x00128E60u, "phantom_body_release", sub_00128E60, contact_glue_phantom_body_release, RET_VOID, contact_writes_decline },
    { 0x00128F50u, "phantom_body_set_in_world", sub_00128F50, contact_glue_phantom_body_set_in_world, RET_VOID, contact_writes_decline },
    { 0x0012A970u, "body_make_from_shape", sub_0012A970, contact_glue_body_make_from_shape, RET_VOID, contact_writes_decline },
    { 0x0012A9A0u, "body_make_from_shape_with_classes", sub_0012A9A0, contact_glue_body_make_from_shape_with_classes, RET_VOID, contact_writes_decline },
    { 0x00129930u, "phantom_body_construct", sub_00129930, contact_glue_phantom_body_construct, RET_INT, contact_writes_phantom_body_construct },
    { 0x00128950u, "box_body_construct", sub_00128950, contact_glue_box_body_construct, RET_INT, contact_writes_box_body_construct },
    { 0x001289F0u, "box_body_construct_from", sub_001289F0, contact_glue_box_body_construct_from, RET_INT, contact_writes_box_body_construct },
    { 0x00134A10u, "sphere_body_construct", sub_00134A10, contact_glue_sphere_body_construct, RET_INT, contact_writes_sphere_body_construct },
    { 0x001314C0u, "capsule_body_construct", sub_001314C0, contact_glue_capsule_body_construct, RET_INT, contact_writes_capsule_body_construct },
    { 0x00135110u, "cornered_body_construct", sub_00135110, contact_glue_cornered_body_construct, RET_INT, contact_writes_cornered_body_construct },
    { 0x00129A40u, "phantom_body_destroy", sub_00129A40, contact_glue_phantom_body_destroy, RET_VOID, contact_writes_decline },
    { 0x0007D390u, "place_test_body_construct", sub_0007D390, contact_glue_place_test_body_construct, RET_INT, contact_writes_place_test_body_construct },
    { 0x00131600u, "capsule_body_delete", sub_00131600, contact_glue_capsule_body_delete, RET_INT, contact_writes_decline },
    { 0x00128FB0u, "phantom_body_set_position", sub_00128FB0, contact_glue_phantom_body_set_position, RET_VOID, contact_writes_decline },
    { 0x00129100u, "phantom_body_set_orientation", sub_00129100, contact_glue_phantom_body_set_orientation, RET_VOID, contact_writes_decline },
    { 0x0012A7E0u, "phantom_body_make", sub_0012A7E0, contact_glue_phantom_body_make, RET_VOID, contact_writes_decline },
    { 0x0012AAB0u, "body_set_filter_named", sub_0012AAB0, contact_glue_body_set_filter_named, RET_VOID, contact_writes_decline },
    { 0x0012AAE0u, "body_set_filter_parts", sub_0012AAE0, contact_glue_body_set_filter_parts, RET_VOID, contact_writes_decline },
    { 0x0012B3D0u, "proxy_move_to", sub_0012B3D0, contact_glue_proxy_move_to, RET_VOID, contact_writes_decline },
    { 0x0012B690u, "proxy_set_owner_layer", sub_0012B690, contact_glue_proxy_set_owner_layer, RET_VOID, contact_writes_decline },
    { 0x0012C4E0u, "entity_body_mass", sub_0012C4E0, contact_glue_entity_body_mass, RET_ST0, contact_writes_none },
    { 0x000755B0u, "entity_wake_and_set_velocity", sub_000755B0, contact_glue_entity_wake_and_set_velocity, RET_VOID, contact_writes_decline },
    { 0x0012C6F0u, "limb_destroy", sub_0012C6F0, contact_glue_limb_destroy, RET_VOID, contact_writes_decline },
    { 0x0012C790u, "limb_push", sub_0012C790, contact_glue_limb_push, RET_VOID, contact_writes_decline },
    { 0x0012C9E0u, "limb_move_to", sub_0012C9E0, contact_glue_limb_move_to, RET_VOID, contact_writes_decline },
    { 0x0012CC50u, "limb_turn_to", sub_0012CC50, contact_glue_limb_turn_to, RET_VOID, contact_writes_decline },
    { 0x0012CE60u, "limb_set_entity", sub_0012CE60, contact_glue_limb_set_entity, RET_VOID, contact_writes_decline },
    { 0x0012C340u, "limb_note_position", sub_0012C340, contact_glue_limb_note_position, RET_INT, contact_writes_limb_note_position },
    { 0x0012C480u, "limb_orientation", sub_0012C480, contact_glue_limb_orientation, RET_INT, contact_writes_limb_orientation },
    { 0x0012CE10u, "limb_note_orientation", sub_0012CE10, contact_glue_limb_note_orientation, RET_INT, contact_writes_limb_note_orientation },
    { 0x0012C530u, "limb_set_entity_4c", sub_0012C530, contact_glue_limb_set_entity_4c, RET_VOID, contact_writes_limb_set_entity_4c },
    { 0x0012C550u, "limb_set_entity_50", sub_0012C550, contact_glue_limb_set_entity_50, RET_VOID, contact_writes_limb_set_entity_50 },
    { 0x0012C650u, "limb_set_contact_wait", sub_0012C650, contact_glue_limb_set_contact_wait, RET_VOID, contact_writes_limb_set_contact_wait },
    { 0x0012C570u, "limb_motion_set_14", sub_0012C570, contact_glue_limb_motion_set_14, RET_VOID, contact_writes_limb_motion_set_14 },
    { 0x0012C5B0u, "limb_motion_set_18", sub_0012C5B0, contact_glue_limb_motion_set_18, RET_VOID, contact_writes_limb_motion_set_18 },
    { 0x00135A70u, "held_limb_motion_set_14", sub_00135A70, contact_glue_held_limb_motion_set_14, RET_VOID, contact_writes_held_limb_motion_set_14 },
    { 0x00135A80u, "held_limb_motion_set_18", sub_00135A80, contact_glue_held_limb_motion_set_18, RET_VOID, contact_writes_held_limb_motion_set_18 },
    { 0x0012C190u, "limb_set_mass", sub_0012C190, contact_glue_limb_set_mass, RET_VOID, contact_writes_decline },
    { 0x0012CF70u, "limb_set_velocity", sub_0012CF70, contact_glue_limb_set_velocity, RET_VOID, contact_writes_decline },
    { 0x0012D0D0u, "limb_set_spin", sub_0012D0D0, contact_glue_limb_set_spin, RET_VOID, contact_writes_decline },
    { 0x0012D230u, "limb_add_torque", sub_0012D230, contact_glue_limb_add_torque, RET_VOID, contact_writes_decline },
    { 0x0012C890u, "limb_drive_to_position", sub_0012C890, contact_glue_limb_drive_to_position, RET_VOID, contact_writes_decline },
    { 0x00132E20u, "limb_drive_to_turn", sub_00132E20, contact_glue_limb_drive_to_turn, RET_VOID, contact_writes_decline },
    { 0x00135190u, "held_limb_set_mass", sub_00135190, contact_glue_held_limb_set_mass, RET_VOID, contact_writes_decline },
    { 0x00135670u, "one_body_set_owner", sub_00135670, contact_glue_one_body_set_owner, RET_VOID, contact_writes_decline },
    { 0x0012D3D0u, "limb_constraint_count", sub_0012D3D0, contact_glue_limb_constraint_count, RET_INT, contact_writes_none },
    { 0x0012E960u, "ragdoll_set_owner_layer", sub_0012E960, contact_glue_ragdoll_set_owner_layer, RET_VOID, contact_writes_decline },
    { 0x0012EE90u, "plain_ragdoll_set_position", sub_0012EE90, ragdoll_glue_plain_set_position, RET_VOID, ragdoll_writes_decline },
    { 0x0012EF10u, "plain_ragdoll_set_orientation", sub_0012EF10, ragdoll_glue_plain_set_orientation, RET_VOID, ragdoll_writes_decline },
    { 0x0012F7D0u, "ragdoll_set_velocity", sub_0012F7D0, ragdoll_glue_set_velocity, RET_VOID, ragdoll_writes_decline },
    { 0x0012F890u, "ragdoll_set_spin", sub_0012F890, ragdoll_glue_set_spin, RET_VOID, ragdoll_writes_decline },
    { 0x0012EE70u, "ragdoll_is_in_world", sub_0012EE70, contact_glue_ragdoll_is_in_world, RET_INT, contact_writes_none },
    { 0x0012EC20u, "ragdoll_set_filter_group", sub_0012EC20, contact_glue_ragdoll_set_filter_group, RET_VOID, contact_writes_decline },
    { 0x0012F950u, "ragdoll_set_entity_4c", sub_0012F950, ragdoll_glue_set_entity_4c, RET_VOID, ragdoll_writes_set_entity_4c },
    { 0x0012F8F0u, "ragdoll_set_entity_50", sub_0012F8F0, ragdoll_glue_set_entity_50, RET_VOID, ragdoll_writes_set_entity_50 },
    { 0x0012F9B0u, "ragdoll_set_motion_14", sub_0012F9B0, ragdoll_glue_set_motion_14, RET_VOID, ragdoll_writes_set_motion_14 },
    { 0x0012FA10u, "ragdoll_set_motion_18", sub_0012FA10, ragdoll_glue_set_motion_18, RET_VOID, ragdoll_writes_set_motion_18 },
    { 0x0012F770u, "ragdoll_velocity", sub_0012F770, ragdoll_glue_velocity, RET_INT, ragdoll_writes_position },
    { 0x0012F830u, "ragdoll_spin", sub_0012F830, ragdoll_glue_spin, RET_INT, ragdoll_writes_position },
    { 0x001267B0u, "ragdoll_set_mass", sub_001267B0, ragdoll_glue_set_mass, RET_VOID, ragdoll_writes_decline },
    { 0x00126840u, "ragdoll_set_in_world", sub_00126840, ragdoll_glue_set_in_world, RET_VOID, ragdoll_writes_decline },
    { 0x0012EC80u, "full_ragdoll_set_in_world", sub_0012EC80, ragdoll_glue_full_set_in_world, RET_VOID, ragdoll_writes_decline },
    { 0x001300A0u, "ragdoll_set_joint_value", sub_001300A0, ragdoll_glue_set_joint_value, RET_VOID, ragdoll_writes_decline },
    { 0x00130100u, "ragdoll_all_limbs_answer", sub_00130100, ragdoll_glue_all_limbs_answer, RET_AL, ragdoll_writes_all_limbs_answer },
    { 0x00127140u, "bone_parents_construct", sub_00127140, ragdoll_glue_bone_parents_construct, RET_INT, ragdoll_writes_bone_parents_construct },
    { 0x00127860u, "bone_parents_assign", sub_00127860, ragdoll_glue_bone_parents_assign, RET_INT, ragdoll_writes_decline },
    { 0x001278F0u, "pose_mapper_assign", sub_001278F0, ragdoll_glue_pose_mapper_assign, RET_INT, ragdoll_writes_decline },
    { 0x001276F0u, "bone_pose_assign", sub_001276F0, ragdoll_glue_bone_pose_assign, RET_INT, ragdoll_writes_decline },
    { 0x00127B80u, "short_lived_pose_construct", sub_00127B80, ragdoll_glue_short_lived_pose_construct, RET_INT, ragdoll_writes_short_lived_pose_construct },
    { 0x00127BF0u, "short_lived_pose_destroy", sub_00127BF0, ragdoll_glue_short_lived_pose_destroy, RET_VOID, ragdoll_writes_short_lived_pose_destroy },
    { 0x00126190u, "ragdoll_put_owner_back", sub_00126190, ragdoll_glue_put_owner_back, RET_VOID, ragdoll_writes_decline },
    { 0x001266A0u, "ragdoll_set_position", sub_001266A0, ragdoll_glue_set_position, RET_VOID, ragdoll_writes_decline },
    { 0x00126720u, "ragdoll_set_orientation", sub_00126720, ragdoll_glue_set_orientation, RET_VOID, ragdoll_writes_decline },
    { 0x00126C10u, "ragdoll_hear_contact", sub_00126C10, ragdoll_glue_hear_contact, RET_VOID, ragdoll_writes_decline },
    { 0x001261E0u, "ragdoll_limb_pose", sub_001261E0, ragdoll_glue_limb_pose, RET_VOID, ragdoll_writes_decline },
    { 0x001261F0u, "ragdoll_bones_to_limbs", sub_001261F0, ragdoll_glue_bones_to_limbs, RET_VOID, ragdoll_writes_decline },
    { 0x00126200u, "ragdoll_limbs_to_bones", sub_00126200, ragdoll_glue_limbs_to_bones, RET_VOID, ragdoll_writes_decline },
    { 0x00126210u, "ragdoll_position", sub_00126210, ragdoll_glue_position, RET_INT, ragdoll_writes_position },
    { 0x00126230u, "ragdoll_orientation", sub_00126230, ragdoll_glue_orientation, RET_INT, ragdoll_writes_orientation },
    { 0x00126300u, "ragdoll_owner_place", sub_00126300, ragdoll_glue_owner_place, RET_VOID, ragdoll_writes_owner_place },
    { 0x00126410u, "ragdoll_pose_to_bones", sub_00126410, ragdoll_glue_pose_to_bones, RET_VOID, ragdoll_writes_pose_to_bones },
    { 0x00126EF0u, "ragdoll_pose_from_bones", sub_00126EF0, ragdoll_glue_pose_from_bones, RET_VOID, ragdoll_writes_pose_from_bones },
    { 0x00127790u, "ragdoll_find_corrections", sub_00127790, ragdoll_glue_find_corrections, RET_VOID, ragdoll_writes_decline },
    { 0x00128040u, "ragdoll_make_maps", sub_00128040, ragdoll_glue_make_maps, RET_AL, ragdoll_writes_decline },
    { 0x00130650u, "limbed_ragdoll_construct", sub_00130650, ragdoll_glue_limbed_ragdoll_construct, RET_INT, ragdoll_writes_decline },
    { 0x0012D960u, "saved_simulation_read", sub_0012D960, ragdoll_glue_saved_simulation_read, RET_VOID, ragdoll_writes_decline },
    { 0x00127260u, "ragdoll_construct", sub_00127260, ragdoll_glue_construct, RET_INT, ragdoll_writes_decline },
    { 0x001287A0u, "ragdoll_set_owner", sub_001287A0, ragdoll_glue_set_owner, RET_VOID, ragdoll_writes_decline },
    { 0x001337D0u, "ragdoll_reset_pulls", sub_001337D0, ragdoll_glue_reset_pulls, RET_VOID, ragdoll_writes_reset_pulls },
    { 0x00133900u, "ragdoll_enter_state", sub_00133900, ragdoll_glue_enter_state, RET_AL, ragdoll_writes_reset_pulls },
    { 0x001339E0u, "ragdoll_leave_state", sub_001339E0, ragdoll_glue_leave_state, RET_AL, ragdoll_writes_reset_pulls },
    { 0x001338D0u, "ragdoll_pulled_start", sub_001338D0, ragdoll_glue_pulled_start, RET_VOID, ragdoll_writes_decline },
    { 0x001338E0u, "ragdoll_set_pull_rate", sub_001338E0, ragdoll_glue_set_pull_rate, RET_VOID, ragdoll_writes_set_pull_rate },
    { 0x001339F0u, "ragdoll_make_motor", sub_001339F0, ragdoll_glue_make_motor, RET_AL, ragdoll_writes_decline },
    { 0x00133B70u, "pulled_ragdoll_follow", sub_00133B70, ragdoll_glue_pulled_follow, RET_VOID, ragdoll_writes_decline },
    { 0x0012E630u, "boned_ragdoll_follow", sub_0012E630, ragdoll_glue_boned_follow, RET_VOID, ragdoll_writes_decline },
    { 0x0012D7F0u, "ragdoll_is_made", sub_0012D7F0, ragdoll_glue_is_made, RET_INT, ragdoll_writes_none },
    { 0x0012FE80u, "ragdoll_has_entity", sub_0012FE80, ragdoll_glue_has_entity, RET_INT, ragdoll_writes_none },
    { 0x00130D80u, "ragdoll_from_file", sub_00130D80, ragdoll_glue_from_file, RET_INT, ragdoll_writes_decline },
    { 0x00135520u, "one_body_follow", sub_00135520, ragdoll_glue_one_body_follow, RET_VOID, ragdoll_writes_decline },
    { 0x00135BF0u, "one_body_from_file", sub_00135BF0, ragdoll_glue_one_body_from_file, RET_INT, ragdoll_writes_decline },
    { 0x00135690u, "one_body_is_made", sub_00135690, ragdoll_glue_one_body_is_made, RET_INT, ragdoll_writes_none },
    { 0x00135A90u, "one_body_construct", sub_00135A90, ragdoll_glue_one_body_construct, RET_INT, ragdoll_writes_decline },
    { 0x00131630u, "capsule_body_shape", sub_00131630, contact_glue_capsule_body_shape, RET_INT, contact_writes_capsule_body_shape },
    { 0x00131AE0u, "simulation_owner_destroy", sub_00131AE0, contact_glue_simulation_owner_destroy, RET_VOID, contact_writes_decline },
    { 0x00131B50u, "ragdoll_table_open", sub_00131B50, contact_glue_ragdoll_table_open, RET_VOID, contact_writes_decline },
    { 0x00132180u, "ragdoll_keeper_delete", sub_00132180, contact_glue_ragdoll_keeper_delete, RET_VOID, contact_writes_decline },
    { 0x00132150u, "ragdoll_keeper_make", sub_00132150, contact_glue_ragdoll_keeper_make, RET_INT, contact_writes_decline },
    { 0x001324F0u, "body_make_with_classes", sub_001324F0, contact_glue_body_make_with_classes, RET_VOID, contact_writes_decline },
    { 0x00132770u, "entity_body_place", sub_00132770, contact_glue_entity_body_place, RET_INT, contact_writes_entity_body_place },
    { 0x00132E90u, "entity_body_put_at", sub_00132E90, contact_glue_entity_body_put_at, RET_VOID, contact_writes_decline },
    { 0x00132F60u, "entity_body_move_to", sub_00132F60, contact_glue_entity_body_move_to, RET_VOID, contact_writes_decline },
    { 0x00133100u, "entity_body_set_orientation", sub_00133100, contact_glue_entity_body_set_orientation, RET_VOID, contact_writes_decline },
    { 0x00133180u, "entity_body_turn_to", sub_00133180, contact_glue_entity_body_turn_to, RET_VOID, contact_writes_decline },
    { 0x00132B00u, "shape_pair_make", sub_00132B00, contact_glue_shape_pair_make, RET_INT, contact_writes_shape_pair_make },
    { 0x00133270u, "entity_body_destroy", sub_00133270, contact_glue_entity_body_destroy, RET_VOID, contact_writes_decline },
    { 0x00133E50u, "contact_list_release", sub_00133E50, contact_glue_contact_list_release, RET_VOID, contact_writes_decline },
    { 0x001346F0u, "contact_list_destroy", sub_001346F0, contact_glue_contact_list_destroy, RET_VOID, contact_writes_decline },
    { 0x00134920u, "contact_event_fill", sub_00134920, contact_glue_contact_event_fill, RET_INT, contact_writes_contact_event_fill },
    { 0x00134510u, "contact_point_heard", sub_00134510, contact_glue_contact_point_heard, RET_VOID, contact_writes_contact_point_heard },
    { 0x00132100u, "simulation_gravity", sub_00132100, contact_glue_simulation_gravity, RET_VOID, contact_writes_simulation_gravity },
    { 0x00134A80u, "sphere_body_shape", sub_00134A80, contact_glue_sphere_body_shape, RET_INT, contact_writes_sphere_body_shape },
    { 0x0012B2F0u, "proxy_step", sub_0012B2F0, contact_glue_proxy_step, RET_VOID, contact_writes_decline },
    { 0x0012B4F0u, "proxies_met", sub_0012B4F0, contact_glue_proxies_met, RET_VOID, contact_writes_decline },
    { 0x0018A4F0u, "simulated_proxy_shape", sub_0018A4F0, contact_glue_simulated_proxy_shape, RET_INT, contact_writes_none },
    { 0x0012B610u, "proxy_set_in_world", sub_0012B610, contact_glue_proxy_set_in_world, RET_VOID, contact_writes_decline },
    { 0x0012B6C0u, "proxy_construct", sub_0012B6C0, contact_glue_proxy_construct, RET_INT, contact_writes_proxy_construct },
    { 0x0012B890u, "proxy_destroy", sub_0012B890, contact_glue_proxy_destroy, RET_VOID, contact_writes_decline },
    { 0x00124E40u, "character_stand_in_construct", sub_00124E40, contact_glue_character_stand_in_construct, RET_INT, contact_writes_character_stand_in_construct },
    { 0x00134FB0u, "cornered_body_shape", sub_00134FB0, contact_glue_cornered_body_shape, RET_INT, contact_writes_cornered_body_shape },
    { 0x000B85F0u, "sphere_shape_copy", sub_000B85F0, contact_glue_sphere_shape_copy, RET_INT, contact_writes_sphere_body_shape },
    { 0x000B8510u, "capsule_shape_copy", sub_000B8510, contact_glue_capsule_shape_copy, RET_INT, contact_writes_capsule_body_shape },
    { 0x00135A20u, "limb_stand_in_set_velocity", sub_00135A20, contact_glue_limb_stand_in_set_velocity, RET_VOID, contact_writes_decline },
    { 0x00135A40u, "limb_stand_in_set_spin", sub_00135A40, contact_glue_limb_stand_in_set_spin, RET_VOID, contact_writes_decline },
    { 0x00136CD0u, "character_body_clear", sub_00136CD0, contact_glue_character_body_clear, RET_VOID, contact_writes_decline },
    { 0x00136600u, "thing_body_delete", sub_00136600, contact_glue_thing_body_delete, RET_INT, contact_writes_decline },
    { 0x00136D40u, "character_body_delete", sub_00136D40, contact_glue_character_body_delete, RET_INT, contact_writes_decline },
    { 0x00136F10u, "compound_body_add_shape", sub_00136F10, contact_glue_compound_body_add_shape, RET_INT, contact_writes_decline },
    { 0x00136DF0u, "compound_body_shape", sub_00136DF0, contact_glue_compound_body_shape, RET_INT, contact_writes_decline },
    { 0x00137640u, "stand_in_base_construct", sub_00137640, contact_glue_stand_in_base_construct, RET_INT, contact_writes_stand_in_base_construct },
    { 0x00138B80u, "shape_list_word_store", sub_00138B80, contact_glue_shape_list_word_store, RET_INT, contact_writes_shape_list_word_store },
    { 0x00136470u, "mesh_body_shape", sub_00136470, contact_glue_mesh_body_shape, RET_INT, contact_writes_decline },
    { 0x0012AFE0u, "compound_add_box", sub_0012AFE0, contact_glue_compound_add_box, RET_INT, contact_writes_decline },
    { 0x001319A0u, "compound_add_sphere", sub_001319A0, contact_glue_compound_add_sphere, RET_INT, contact_writes_decline },
    { 0x00134C70u, "compound_add_capsule", sub_00134C70, contact_glue_compound_add_capsule, RET_INT, contact_writes_decline },
    { 0x000C0290u, "phantom_tell_entered", sub_000C0290, contact_glue_phantom_tell_entered, RET_INT, contact_writes_decline },
    { 0x000C02F0u, "phantom_tell_left", sub_000C02F0, contact_glue_phantom_tell_left, RET_VOID, contact_writes_decline },
    { 0x000C04C0u, "box_phantom_object_left", sub_000C04C0, contact_glue_box_phantom_object_left, RET_VOID, contact_writes_decline },
    { 0x000C0530u, "box_phantom_object_entered", sub_000C0530, contact_glue_box_phantom_object_entered, RET_VOID, contact_writes_decline },
    { 0x000AF690u, "body_phantom_object_left", sub_000AF690, contact_glue_body_phantom_object_left, RET_VOID, contact_writes_decline },
    { 0x000AF620u, "body_phantom_object_entered", sub_000AF620, contact_glue_body_phantom_object_entered, RET_VOID, contact_writes_decline },
    { 0x000C5890u, "world_tell_body_added", sub_000C5890, contact_glue_world_tell_body_added, RET_VOID, contact_writes_decline },
    { 0x000C5F10u, "world_tell_step_done", sub_000C5F10, contact_glue_world_tell_step_done, RET_VOID, contact_writes_decline },
    { 0x000C5FB0u, "world_tell_collision_done", sub_000C5FB0, contact_glue_world_tell_collision_done, RET_VOID, contact_writes_decline },
    { 0x000C5C50u, "world_tell_contact", sub_000C5C50, contact_glue_world_tell_contact, RET_VOID, contact_writes_decline },
    { 0x000C3920u, "body_tell_contact", sub_000C3920, contact_glue_body_tell_contact, RET_VOID, contact_writes_decline },
    { 0x000C57B0u, "world_tell_action_added", sub_000C57B0, contact_glue_world_tell_action_added, RET_VOID, contact_writes_decline },
    { 0x000C5900u, "world_tell_body_removed", sub_000C5900, contact_glue_world_tell_body_removed, RET_VOID, contact_writes_decline },
    { 0x000C5970u, "world_tell_phantom_added", sub_000C5970, contact_glue_world_tell_phantom_added, RET_VOID, contact_writes_decline },
    { 0x000C59E0u, "world_tell_phantom_removed", sub_000C59E0, contact_glue_world_tell_phantom_removed, RET_VOID, contact_writes_decline },
    { 0x000C5A50u, "world_tell_constraint_added", sub_000C5A50, contact_glue_world_tell_constraint_added, RET_VOID, contact_writes_decline },
    { 0x000C5AC0u, "world_tell_constraint_removed", sub_000C5AC0, contact_glue_world_tell_constraint_removed, RET_VOID, contact_writes_decline },
    { 0x000C7A60u, "contact_point_add", sub_000C7A60, contact_glue_contact_point_add, RET_INT, contact_writes_decline },
    { 0x000C7D20u, "constraint_leave_island", sub_000C7D20, contact_glue_constraint_leave_island, RET_VOID, contact_writes_decline },
    { 0x000C6DB0u, "things_leave_alone", sub_000C6DB0, contact_glue_things_leave_alone, RET_INT, contact_writes_things_leave_alone },
    { 0x000C6C90u, "body_contact_construct", sub_000C6C90, contact_glue_body_contact_construct, RET_INT, contact_writes_decline },
    { 0x000C5CE0u, "world_tell_end", sub_000C5CE0, contact_glue_world_tell_end, RET_VOID, contact_writes_decline },
    { 0x000C5B30u, "world_tell_point_added", sub_000C5B30, contact_glue_world_tell_point_added, RET_VOID, contact_writes_decline },
    { 0x000C5BC0u, "world_tell_point_removed", sub_000C5BC0, contact_glue_world_tell_point_removed, RET_VOID, contact_writes_decline },
    { 0x000C3840u, "body_tell_point_added", sub_000C3840, contact_glue_body_tell_point_added, RET_VOID, contact_writes_decline },
    { 0x000C38B0u, "body_tell_point_removed", sub_000C38B0, contact_glue_body_tell_point_removed, RET_VOID, contact_writes_decline },
    { 0x000C3720u, "body_tell_destroyed", sub_000C3720, contact_glue_body_tell_destroyed, RET_VOID, contact_writes_decline },
    { 0x000C37B0u, "body_tell_removed", sub_000C37B0, contact_glue_body_tell_removed, RET_VOID, contact_writes_decline },
    { 0x00123EE0u, "swept_mover_fit_phantom", sub_00123EE0, contact_glue_swept_mover_fit_phantom, RET_VOID, contact_writes_decline },
    { 0x001242E0u, "mover_find_hit", sub_001242E0, contact_glue_mover_find_hit, RET_AL, contact_writes_decline },
    { 0x00124460u, "swept_mover_make_phantom", sub_00124460, contact_glue_swept_mover_make_phantom, RET_VOID, contact_writes_decline },
    { 0x0012AC30u, "shape_hit_user_data", sub_0012AC30, contact_glue_shape_hit_user_data, RET_INT, contact_writes_none },
    { 0x0012BE00u, "body_touched", sub_0012BE00, contact_glue_body_touched, RET_VOID, contact_writes_body_touched },
    { 0x00157FA0u, "box_pair_construct", sub_00157FA0, contact_glue_box_pair_construct, RET_INT, contact_writes_box_pair_construct },
    { 0x001686E0u, "box_axis_direction", sub_001686E0, contact_glue_box_axis_direction, RET_VOID, contact_writes_box_axis_direction },
    { 0x00168830u, "box_edge_offsets", sub_00168830, contact_glue_box_edge_offsets, RET_INT, contact_writes_box_arg0_vector },
    { 0x001688F0u, "box_corner_feature", sub_001688F0, contact_glue_box_corner_feature, RET_INT, contact_writes_box_face_feature },
    { 0x001689A0u, "box_contact_on_a", sub_001689A0, contact_glue_box_contact_on_a, RET_INT, contact_writes_box_contact_point },
    { 0x00168BB0u, "box_contact_on_edges", sub_00168BB0, contact_glue_box_contact_on_edges, RET_INT, contact_writes_box_contact_point },
    { 0x00169890u, "box_deepest_corner", sub_00169890, contact_glue_box_deepest_corner, RET_INT, contact_writes_box_face_feature },
    { 0x00169B70u, "box_edge_axis", sub_00169B70, contact_glue_box_edge_axis, RET_VOID, contact_writes_box_edge_axis },
    { 0x00165B50u, "triangle_support_point", sub_00165B50, matrix_glue_triangle_support_point, RET_INT, matrix_writes_triangle_support_point },
    { 0x000C1190u, "placement_cache_first", sub_000C1190, matrix_glue_placement_cache_first, RET_INT, matrix_writes_placement_cache_first },
    { 0x000C1160u, "placement_limits_set", sub_000C1160, matrix_glue_placement_limits_set, RET_VOID, matrix_writes_placement_limits_set },
    { 0x000C1130u, "placement_limits_get", sub_000C1130, matrix_glue_placement_limits_get, RET_VOID, matrix_writes_placement_limits_get },
    { 0x000C1330u, "placement_cache_set_tolerance", sub_000C1330, matrix_glue_placement_cache_set_tolerance, RET_ST0, matrix_writes_placement_cache_set_tolerance },
    { 0x000C1400u, "placement_cache_construct", sub_000C1400, matrix_glue_placement_cache_construct, RET_INT, matrix_writes_placement_cache_construct },
    { 0x000C1260u, "placement_cache_second", sub_000C1260, matrix_glue_placement_cache_second, RET_INT, matrix_writes_placement_cache_second },
    { 0x000C0EC0u, "body_step_wide", sub_000C0EC0, matrix_glue_body_step_wide, RET_INT, matrix_writes_body_step },
    { 0x000C1000u, "body_step", sub_000C1000, matrix_glue_body_step, RET_INT, matrix_writes_body_step },
    { 0x001A65D0u, "capsule_world_bounds_variant", sub_001A65D0, matrix_glue_capsule_world_bounds_variant, RET_INT, matrix_writes_arg2_box },
    { 0x001A6210u, "convex_clip_segment", sub_001A6210, clipping_glue_convex_clip_segment, RET_INT, clipping_writes_convex_clip_segment },
    { 0x000B71E0u, "box_clip_segment", sub_000B71E0, clipping_glue_box_clip_segment, RET_INT, clipping_writes_convex_clip_segment },
    { 0x000B8130u, "sphere_clip_segment", sub_000B8130, clipping_glue_sphere_clip_segment, RET_INT, clipping_writes_sphere_clip_segment },
    { 0x000B74B0u, "convex_cast_ray", sub_000B74B0, clipping_glue_convex_cast_ray, RET_VOID, clipping_writes_convex_cast_ray },
    { 0x000D6480u, "mat4_multiply_to_this", sub_000D6480, matrix_glue_multiply_to_this, RET_INT, matrix_writes_mat4_this },
    { 0x000F3710u, "attached_part_place", sub_000F3710, matrix_glue_attached_part_place, RET_INT, matrix_writes_attached_part_place },
    { 0x000F3630u, "attached_part_load", sub_000F3630, matrix_glue_attached_part_load, RET_VOID, matrix_writes_decline },
    { 0x0001AFD0u, "construct_226e60", sub_0001AFD0, classes_glue_construct_226e60, RET_INT, classes_writes_construct_226e60 },
    { 0x00011030u, "array_construct", sub_00011030, classes_glue_array_construct, RET_VOID, classes_writes_decline },
    { 0x0001BEF0u, "wander_state_construct", sub_0001BEF0, classes_glue_wander_state_construct, RET_INT, classes_writes_decline },
    { 0x0001F8F0u, "class_22744c_destroy", sub_0001F8F0, classes_glue_class_22744c_destroy, RET_VOID, classes_writes_decline },
    { 0x00020F90u, "station_state_construct", sub_00020F90, classes_glue_station_state_construct, RET_INT, classes_writes_decline },
    { 0x0001D010u, "state_227170_construct", sub_0001D010, classes_glue_state_227170_construct, RET_INT, classes_writes_decline },
    { 0x000280B0u, "state_227de8_construct", sub_000280B0, classes_glue_state_227de8_construct, RET_INT, classes_writes_decline },
    { 0x00033250u, "placed_motion_construct", sub_00033250, classes_glue_placed_motion_construct, RET_INT, classes_writes_decline },
    { 0x00034F60u, "directed_motion_construct", sub_00034F60, classes_glue_directed_motion_construct, RET_INT, classes_writes_decline },
    { 0x000217A0u, "resource_state_construct", sub_000217A0, classes_glue_resource_state_construct, RET_INT, classes_writes_decline },
    { 0x000221C0u, "class_22791c_destroy", sub_000221C0, classes_glue_class_22791c_destroy, RET_VOID, classes_writes_decline },
    { 0x00022840u, "capsule_state_construct", sub_00022840, classes_glue_capsule_state_construct, RET_INT, classes_writes_decline },
    { 0x00025D50u, "state_227aa8_delete", sub_00025D50, classes_glue_state_227aa8_delete, RET_INT, classes_writes_decline },
    { 0x00023470u, "state_227990_delete", sub_00023470, classes_glue_state_227990_delete, RET_INT, classes_writes_decline },
    { 0x00028300u, "body_value_state_leave", sub_00028300, classes_glue_body_value_state_leave, RET_VOID, classes_writes_decline },
    { 0x000299C0u, "state_22803c_enter", sub_000299C0, classes_glue_state_22803c_enter, RET_VOID, classes_writes_decline },
    { 0x000327F0u, "character_motion_construct", sub_000327F0, classes_glue_character_motion_construct, RET_INT, classes_writes_decline },
    { 0x00034FF0u, "class_228980_destroy", sub_00034FF0, classes_glue_class_228980_destroy, RET_VOID, classes_writes_class_228980_destroy },
    { 0x0004BF30u, "class_229838_destroy", sub_0004BF30, classes_glue_class_229838_destroy, RET_VOID, classes_writes_decline },
    { 0x000CFB60u, "destroy_232a14", sub_000CFB60, objects_glue_destroy_232a14, RET_INT, objects_writes_destroy_232a14 },
    { 0x0008AD10u, "sorted_pair_table_find", sub_0008AD10, containers_glue_sorted_pair_table_find, RET_INT, containers_writes_sorted_pair_table_find },
    { 0x00094D00u, "inline_array24_clear", sub_00094D00, containers_glue_inline_array24_clear, RET_INT, containers_writes_inline_array24_clear },
    { 0x0001AF40u, "destroy_226e60", sub_0001AF40, containers_glue_destroy_226e60, RET_INT, containers_writes_destroy_226e60 },
    { 0x000299B0u, "array_owner_derived_delete", sub_000299B0, containers_glue_array_owner_derived_delete, RET_INT, containers_writes_destroy_226e60 },
    { 0x00028560u, "state_22803c_delete", sub_00028560, containers_glue_state_22803c_delete, RET_INT, containers_writes_state_delete },
    { 0x0001C630u, "state_delete", sub_0001C630, containers_glue_state_delete, RET_INT, containers_writes_state_delete },
    { 0x0001C260u, "state_with_part_delete", sub_0001C260, containers_glue_state_with_part_delete, RET_INT, containers_writes_state_with_part_delete },
    { 0x00029480u, "state_with_part_vtables_delete", sub_00029480, containers_glue_state_with_part_vtables_delete, RET_INT, containers_writes_state_with_part_delete },
    { 0x00139470u, "lua_is_userdata", sub_00139470, objects_glue_lua_is_userdata, RET_INT, objects_writes_none },
    { 0x001393F0u, "lua_is_function", sub_001393F0, objects_glue_lua_is_function, RET_INT, objects_writes_none },
    { 0x000D7430u, "oriented_box_set", sub_000D7430, geometry_glue_oriented_box_set, RET_INT, geometry_writes_oriented_box_set },
    { 0x000AF6C0u, "place_and_size", sub_000AF6C0, geometry_glue_place_and_size, RET_VOID, geometry_writes_place_and_size },
    { 0x000A9C30u, "watch_boxes12_construct", sub_000A9C30, geometry_glue_watch_boxes12_construct, RET_INT, geometry_writes_watch_boxes12_construct },
    { 0x000A95B0u, "watch_boxes2_construct", sub_000A95B0, geometry_glue_watch_boxes2_construct, RET_INT, geometry_writes_watch_boxes2_construct },
    { 0x000D6DA0u, "oriented_box_transform", sub_000D6DA0, geometry_glue_oriented_box_transform, RET_VOID, geometry_writes_oriented_box_set },
    { 0x0005F840u, "box_screen_place", sub_0005F840, geometry_glue_box_screen_place, RET_VOID, geometry_writes_box_screen_place },
    { 0x0001EDB0u, "sorted_value_key_insert", sub_0001EDB0, containers_glue_sorted_value_key_insert, RET_INT, containers_writes_sorted_value_key_insert },
    { 0x000AADB0u, "lod_measure_squared", sub_000AADB0, lod_glue_measure_squared, RET_ST0, lod_writes_measure_squared },
    { 0x000AB360u, "placed_wanted", sub_000AB360, lod_glue_placed_wanted, RET_AL, lod_writes_placed_wanted },
    { 0x000AB240u, "placed_put_away", sub_000AB240, lod_glue_placed_put_away, RET_VOID, lod_writes_decline },
    { 0x000F31F0u, "level_ready", sub_000F31F0, lod_glue_level_ready, RET_AL, lod_writes_decline },
    { 0x000F33B0u, "model_level_ready", sub_000F33B0, lod_glue_model_level_ready, RET_AL, lod_writes_decline },
    { 0x000F3430u, "level_model_make_state", sub_000F3430, lod_glue_level_model_make_state, RET_INT, lod_writes_decline },
    { 0x000F31A0u, "level_state_destroy", sub_000F31A0, lod_glue_level_state_destroy, RET_VOID, lod_writes_decline },
    { 0x000F32D0u, "level_state_forget_found", sub_000F32D0, lod_glue_level_state_forget_found, RET_VOID, lod_writes_decline },
    { 0x000F3880u, "level_part_model_construct", sub_000F3880, lod_glue_level_part_model_construct, RET_INT, lod_writes_level_part_model_construct },
    { 0x000F32E0u, "level_meshes_update_bounds", sub_000F32E0, lod_glue_level_meshes_update_bounds, RET_VOID, lod_writes_level_meshes_update_bounds },
    { 0x000E23A0u, "drawn_node_destroy", sub_000E23A0, lod_glue_drawn_node_destroy, RET_VOID, lod_writes_decline },
    { 0x000E1A90u, "nodes_delete", sub_000E1A90, lod_glue_nodes_delete, RET_INT, lod_writes_decline },
    { 0x00086BB0u, "character_bounds_raise", sub_00086BB0, lod_glue_character_bounds_raise, RET_VOID, lod_writes_character_bounds_raise },
    { 0x000F30E0u, "model_level_request", sub_000F30E0, lod_glue_model_level_request, RET_INT, lod_writes_decline },
    { 0x000E2C90u, "model_lod_update", sub_000E2C90, lod_glue_model_lod_update, RET_VOID, lod_writes_decline },
    { 0x000E5150u, "lod_pass", sub_000E5150, lod_glue_pass, RET_VOID, lod_writes_decline },
    { 0x000F2A40u, "grid_rect_set", sub_000F2A40, lod_glue_grid_rect_set, RET_INT, lod_writes_grid_rect_set },
    { 0x000E8290u, "fade_plane", sub_000E8290, lod_glue_fade_plane, RET_VOID, lod_writes_fade_plane },
    { 0x000F3CD0u, "camera_plane_in_node", sub_000F3CD0, lod_glue_camera_plane_in_node, RET_VOID, lod_writes_camera_plane_in_node },
    { 0x000F6F70u, "level_model_draw", sub_000F6F70, lod_glue_level_model_draw, RET_VOID, lod_writes_decline },
    { 0x000F6E40u, "model_level_choose", sub_000F6E40, lod_glue_model_level_choose, RET_AL, lod_writes_decline },
    { 0x000E6FD0u, "transform_add", sub_000E6FD0, draw_glue_transform_add, RET_INT, draw_writes_transform_add },
    { 0x000E9E80u, "fog_colour_set", sub_000E9E80, draw_glue_fog_colour_set, RET_VOID, draw_writes_decline },
    { 0x000F7C90u, "item_light", sub_000F7C90, draw_glue_item_light, RET_AL, draw_writes_item_light },
    { 0x000EF570u, "mesh_draw", sub_000EF570, draw_glue_mesh_draw, RET_VOID, draw_writes_mesh },
    { 0x000EFAD0u, "mesh_draw_depth", sub_000EFAD0, draw_glue_mesh_draw_depth, RET_VOID, draw_writes_mesh },
    { 0x000EFD40u, "mesh_draw_tint", sub_000EFD40, draw_glue_mesh_draw_tint, RET_VOID, draw_writes_mesh },
    { 0x000EF890u, "mesh_draw_glow", sub_000EF890, draw_glue_mesh_draw_glow, RET_VOID, draw_writes_mesh },
    { 0x000EFF80u, "mesh_item_draw", sub_000EFF80, draw_glue_mesh_item_draw, RET_VOID, draw_writes_mesh_item_draw },
    { 0x000F6420u, "scene_draw", sub_000F6420, draw_glue_scene_draw, RET_VOID, draw_writes_decline },
    { 0x000AFEC0u, "ambient_effects_step", sub_000AFEC0, draw_glue_ambient_effects_step, RET_VOID, draw_writes_decline },
    { 0x00093480u, "ribbon_draw", sub_00093480, draw_glue_ribbon_draw, RET_VOID, draw_writes_decline },
    { 0x000AF8C0u, "ambient_effects_draw", sub_000AF8C0, draw_glue_ambient_effects_draw, RET_VOID, draw_writes_decline },
    { 0x0005CA40u, "picture_layer_draw", sub_0005CA40, draw_glue_picture_layer_draw, RET_VOID, draw_writes_decline },
    { 0x000EF100u, "mesh_shadow_draw", sub_000EF100, draw_glue_mesh_shadow_draw, RET_VOID, draw_writes_mesh_shadow_draw },
    { 0x000EDE70u, "skinned_shadow_draw", sub_000EDE70, draw_glue_skinned_shadow_draw, RET_VOID, draw_writes_skinned_shadow_draw },
    { 0x000EE2F0u, "skin_draw", sub_000EE2F0, draw_glue_skin_draw, RET_VOID, draw_writes_skin_draw },
    { 0x000EE790u, "skin_draw_depth", sub_000EE790, draw_glue_skin_draw_depth, RET_VOID, draw_writes_skin_draw_depth },
    { 0x000EEBC0u, "skin_item_draw", sub_000EEBC0, draw_glue_skin_item_draw, RET_VOID, draw_writes_skin_item_draw },
    { 0x000EBFD0u, "draw_queue_create", sub_000EBFD0, draw_glue_draw_queue_create, RET_VOID, draw_writes_decline },
    { 0x000E1900u, "pose_matrices_allocate", sub_000E1900, draw_glue_pose_matrices_allocate, RET_VOID, draw_writes_decline },
    { 0x000EC4E0u, "depth_band_fill", sub_000EC4E0, draw_glue_depth_band_fill, RET_VOID, draw_writes_depth_band_fill },
    { 0x000EA7E0u, "shadow_volumes_end", sub_000EA7E0, draw_glue_shadow_volumes_end, RET_VOID, draw_writes_decline },
    { 0x000EA6C0u, "shadow_volumes_begin", sub_000EA6C0, draw_glue_shadow_volumes_begin, RET_VOID, draw_writes_decline },
    { 0x000E8F30u, "screen_buffers_create", sub_000E8F30, draw_glue_screen_buffers_create, RET_VOID, draw_writes_decline },
    { 0x000E8DB0u, "screen_quad_draw", sub_000E8DB0, draw_glue_screen_quad_draw, RET_VOID, draw_writes_decline },
    { 0x000EC360u, "flat_shader_create", sub_000EC360, draw_glue_flat_shader_create, RET_VOID, draw_writes_decline },
    { 0x000E86A0u, "plants_shader_create", sub_000E86A0, draw_glue_plants_shader_create, RET_VOID, draw_writes_decline },
    { 0x000E6610u, "material_apply", sub_000E6610, draw_glue_material_apply, RET_VOID, draw_writes_decline },
    { 0x000E6150u, "textures_and_states_start", sub_000E6150, draw_glue_textures_and_states_start, RET_VOID, draw_writes_decline },
    { 0x000E5870u, "pixel_shaders_create", sub_000E5870, draw_glue_pixel_shaders_create, RET_VOID, draw_writes_decline },
    { 0x000E0A40u, "screen_picture_begin", sub_000E0A40, draw_glue_screen_picture_begin, RET_VOID, draw_writes_decline },
    { 0x000E09F0u, "screen_picture_release", sub_000E09F0, draw_glue_screen_picture_release, RET_VOID, draw_writes_decline },
    { 0x000E08E0u, "screen_picture_keep", sub_000E08E0, draw_glue_screen_picture_keep, RET_AL, draw_writes_decline },
    { 0x000E06F0u, "screen_device_create", sub_000E06F0, draw_glue_screen_device_create, RET_INT, draw_writes_decline },
    { 0x000E0510u, "screen_frame_set", sub_000E0510, draw_glue_screen_frame_set, RET_VOID, draw_writes_decline },
    { 0x000E03F0u, "screen_viewport_set", sub_000E03F0, draw_glue_screen_viewport_set, RET_VOID, draw_writes_decline },
    { 0x000E0370u, "device_unbind", sub_000E0370, draw_glue_device_unbind, RET_VOID, draw_writes_decline },
    { 0x000E0300u, "screen_clear", sub_000E0300, draw_glue_screen_clear, RET_VOID, draw_writes_decline },
    { 0x000F75B0u, "bone_parts_shadow_draw", sub_000F75B0, draw_glue_bone_parts_shadow_draw, RET_VOID, draw_writes_decline },
    { 0x000F7390u, "bone_parts_draw", sub_000F7390, draw_glue_bone_parts_draw, RET_VOID, draw_writes_decline },
    { 0x000F72A0u, "bone_parts_prepare", sub_000F72A0, draw_glue_bone_parts_prepare, RET_AL, draw_writes_decline },
    { 0x000F7340u, "bone_parts_pass_request", sub_000F7340, draw_glue_bone_parts_pass_request, RET_VOID, draw_writes_decline },
    { 0x000E7150u, "sky_draw", sub_000E7150, draw_glue_sky_draw, RET_VOID, draw_writes_sky_draw },
    { 0x000F1B00u, "particles_draw", sub_000F1B00, draw_glue_particles_draw, RET_VOID, draw_writes_particles_draw },
    { 0x000F17E0u, "particles_begin", sub_000F17E0, draw_glue_particles_begin, RET_INT, draw_writes_decline },
    { 0x000E7970u, "model_draw_through_other", sub_000E7970, draw_glue_model_draw_through_other, RET_VOID, draw_writes_decline },
    { 0x000E0C00u, "picture_finished", sub_000E0C00, draw_glue_picture_finished, RET_VOID, draw_writes_decline },
    { 0x000E9650u, "picture_draw", sub_000E9650, draw_glue_picture_draw, RET_VOID, draw_writes_decline },
    { 0x000EA0D0u, "commands_run", sub_000EA0D0, draw_glue_commands_run, RET_VOID, draw_writes_decline },
    { 0x000F63C0u, "solids_pool_make", sub_000F63C0, draw_glue_solids_pool_make, RET_VOID, draw_writes_decline },
    { 0x000F1940u, "squares_pool_construct", sub_000F1940, draw_glue_squares_pool_construct, RET_INT, draw_writes_decline },
    { 0x000EA9C0u, "shadows_fill", sub_000EA9C0, draw_glue_shadows_fill, RET_VOID, draw_writes_decline },
    { 0x000E1470u, "gamma_ramp_set", sub_000E1470, draw_glue_gamma_ramp_set, RET_VOID, draw_writes_decline },
    { 0x000E1220u, "graphics_finish_all", sub_000E1220, draw_glue_graphics_finish_all, RET_VOID, draw_writes_decline },
    { 0x000E0F50u, "picture_start", sub_000E0F50, draw_glue_picture_start, RET_VOID, draw_writes_decline },
    { 0x000E0590u, "vertex_shaders_create", sub_000E0590, draw_glue_vertex_shaders_create, RET_VOID, draw_writes_decline },
    { 0x000E86F0u, "plants_draw", sub_000E86F0, draw_glue_plants_draw, RET_VOID, draw_writes_plants_draw },
    { 0x000ECA70u, "ground_draw", sub_000ECA70, draw_glue_ground_draw, RET_VOID, draw_writes_ground_draw },
    { 0x000ECA10u, "ground_shader_create", sub_000ECA10, draw_glue_ground_shader_create, RET_VOID, draw_writes_decline },
    { 0x000ECCC0u, "water_shader_create", sub_000ECCC0, draw_glue_water_shader_create, RET_VOID, draw_writes_decline },
    { 0x000ED880u, "shader_pair_create", sub_000ED880, draw_glue_shader_pair_create, RET_VOID, draw_writes_decline },
    { 0x000EDBD0u, "skin_shaders_create", sub_000EDBD0, draw_glue_skin_shaders_create, RET_VOID, draw_writes_decline },
    { 0x000EEE60u, "mesh_shaders_create", sub_000EEE60, draw_glue_mesh_shaders_create, RET_VOID, draw_writes_decline },
    { 0x000F0490u, "ground_base_load", sub_000F0490, draw_glue_ground_base_load, RET_VOID, draw_writes_decline },
    { 0x000F06D0u, "ground_buffers_make", sub_000F06D0, draw_glue_ground_buffers_make, RET_VOID, draw_writes_decline },
    { 0x000F09A0u, "skin_buffers_make", sub_000F09A0, draw_glue_skin_buffers_make, RET_VOID, draw_writes_decline },
    { 0x000E9090u, "sprite_strip_draw", sub_000E9090, draw_glue_sprite_strip_draw, RET_VOID, draw_writes_sprite_strip_draw },
    { 0x000E9250u, "world_strips_draw", sub_000E9250, draw_glue_world_strips_draw, RET_VOID, draw_writes_world_strips_draw },
    { 0x000E8FF0u, "loose_buffers_begin", sub_000E8FF0, draw_glue_loose_buffers_begin, RET_VOID, draw_writes_decline },
    { 0x000AD520u, "streak_draw", sub_000AD520, draw_glue_streak_draw, RET_VOID, draw_writes_streak_draw },
    { 0x000ADD60u, "stalks_draw", sub_000ADD60, draw_glue_stalks_draw, RET_VOID, draw_writes_decline },
    { 0x000AD420u, "stalk_foot_draw", sub_000AD420, draw_glue_stalk_foot_draw, RET_VOID, draw_writes_stalk_foot_draw },
    { 0x000ADB70u, "stalk_stem_draw", sub_000ADB70, draw_glue_stalk_stem_draw, RET_VOID, draw_writes_stalk_stem_draw },
    { 0x000AB6E0u, "insect_draw", sub_000AB6E0, draw_glue_insect_draw, RET_VOID, draw_writes_insect_draw },
    { 0x000AB9C0u, "swarm_draw", sub_000AB9C0, draw_glue_swarm_draw, RET_VOID, draw_writes_decline },
    { 0x000EF3B0u, "facing_matrix", sub_000EF3B0, view_glue_facing_matrix, RET_VOID, view_writes_facing_matrix },
    { 0x00032B90u, "timed_state_advance", sub_00032B90, classes_glue_timed_state_advance, RET_VOID, classes_writes_timed_state_advance },
    { 0x000329C0u, "timed_state_float_store", sub_000329C0, classes_glue_timed_state_float_store, RET_INT, classes_writes_timed_state_float_store },
    { 0x00035380u, "steering_take_stock", sub_00035380, classes_glue_steering_take_stock, RET_VOID, classes_writes_decline },
    { 0x000329F0u, "timed_state_update", sub_000329F0, classes_glue_timed_state_update, RET_VOID, classes_writes_decline },
    { 0x001363C0u, "construct_2380c0", sub_001363C0, classes_glue_construct_2380c0, RET_INT, classes_writes_construct_2380c0 },
    { 0x0010D410u, "attachment_make_solid", sub_0010D410, classes_glue_attachment_make_solid, RET_VOID, classes_writes_attachment_make_solid },
    { 0x0010D020u, "solid_parts_construct", sub_0010D020, classes_glue_solid_parts_construct, RET_INT, classes_writes_decline },
    { 0x0010D4D0u, "solid_parts_make", sub_0010D4D0, classes_glue_solid_parts_make, RET_VOID, classes_writes_decline },
    { 0x00094B20u, "inline_array24_insert", sub_00094B20, containers_glue_inline_array24_insert, RET_INT, containers_writes_inline_array24_insert },
    { 0x00094750u, "inline_array24_open_gap", sub_00094750, containers_glue_inline_array24_open_gap, RET_VOID, containers_writes_inline_array24_open_gap },
    { 0x00136E70u, "compound_add_part", sub_00136E70, containers_glue_compound_add_part, RET_INT, containers_writes_compound_add_part },
    { 0x00094D40u, "inline_array24_set_named", sub_00094D40, containers_glue_inline_array24_set_named, RET_VOID, containers_writes_inline_array24_set_named },
    { 0x00094F80u, "inline_array24_construct_named", sub_00094F80, containers_glue_inline_array24_construct_named, RET_INT, containers_writes_name_lists_decline },
    { 0x00094BA0u, "inline_array24_set_only", sub_00094BA0, containers_glue_inline_array24_set_only, RET_INT, containers_writes_inline_array24_set_only },
    { 0x000D6490u, "mat4_multiply_in_place", sub_000D6490, matrix_glue_multiply_in_place, RET_INT, matrix_writes_mat4_this },
    { 0x00107E80u, "helper_value", sub_00107E80, objects_glue_helper_value, RET_INT, objects_writes_helper_value },
    { 0x0007D600u, "inline_array56_insert", sub_0007D600, containers_glue_inline_array56_insert, RET_INT, containers_writes_inline_array56_insert },
    { 0x00134620u, "inline_array56_append", sub_00134620, containers_glue_inline_array56_append, RET_INT, containers_writes_inline_array56_append },
    { 0x000AA590u, "format_take_over", sub_000AA590, vertex_glue_format_take_over, RET_INT, vertex_writes_format_take_over },
    { 0x000AA7B0u, "drawable_step", sub_000AA7B0, vertex_glue_drawable_step, RET_VOID, vertex_writes_drawable_step },
    { 0x000AA860u, "drawable_fade_step", sub_000AA860, vertex_glue_drawable_fade_step, RET_VOID, objects_writes_decline },
    { 0x000AA610u, "construct_22ae78", sub_000AA610, vertex_glue_construct_22ae78, RET_INT, vertex_writes_construct_22ae78 },
    { 0x000AA740u, "resource_drawable_construct", sub_000AA740, vertex_glue_resource_drawable_construct, RET_INT, vertex_writes_resource_drawable_construct },
    { 0x000A9D80u, "object_22ae78_set_fixed", sub_000A9D80, vertex_glue_object_22ae78_set_fixed, RET_INT, vertex_writes_object_22ae78_set_fixed },
    { 0x000AAB60u, "following_drawable_take", sub_000AAB60, vertex_glue_following_drawable_take, RET_VOID, vertex_writes_following_drawable_take },
    { 0x000E2850u, "part_of_kind", sub_000E2850, objects_glue_part_of_kind, RET_INT, objects_writes_none },
    { 0x0011D100u, "chain_release_to_pool", sub_0011D100, lists_glue_chain_release_to_pool, RET_INT, lists_writes_chain_release_to_pool },
    { 0x0011D170u, "effect_parts_take", sub_0011D170, lists_glue_effect_parts_take, RET_AL, objects_writes_decline },
    { 0x000D6BC0u, "oriented_box_corners", sub_000D6BC0, geometry_glue_oriented_box_corners, RET_INT, geometry_writes_oriented_box_corners },
    { 0x00108430u, "model_solid_describe", sub_00108430, geometry_glue_model_solid_describe, RET_VOID, geometry_writes_model_solid_describe },
    { 0x00108670u, "model_second_box_bounds", sub_00108670, geometry_glue_model_second_box_bounds, RET_VOID, geometry_writes_model_box_bounds },
    { 0x001087A0u, "model_first_box_bounds", sub_001087A0, geometry_glue_model_first_box_bounds, RET_VOID, geometry_writes_model_box_bounds },
    { 0x000BB700u, "field_0xc0", sub_000BB700, small_glue_field_0xc0, RET_INT, small_writes_none },
    { 0x000D0A90u, "object_manager", sub_000D0A90, objects_glue_object_manager, RET_INT, objects_writes_none },
    { 0x000E19B0u, "zero_1arg", sub_000E19B0, small_glue_zero_1arg, RET_INT, small_writes_none },
    { 0x000C6FD0u, "init_c36d0_returning_self", sub_000C6FD0, classes_glue_init_c36d0_returning_self, RET_INT, leaves_writes_ecx_18 },
    { 0x00185290u, "init_with_transform", sub_00185290, classes_glue_init_with_transform, RET_INT, classes_writes_init_with_transform },
    { 0x000E4F90u, "named_record_construct", sub_000E4F90, classes_glue_named_record_construct, RET_INT, classes_writes_named_record_construct },
    { 0x000F3410u, "level_state_delete", sub_000F3410, classes_glue_level_state_delete, RET_INT, classes_writes_decline },
    { 0x000F58D0u, "angle_parameters_construct", sub_000F58D0, classes_glue_angle_parameters_construct, RET_INT, classes_writes_angle_parameters_construct },
    { 0x000E5010u, "ten_value_parameters_construct", sub_000E5010, classes_glue_ten_value_parameters_construct, RET_INT, classes_writes_ten_value_parameters_construct },
    { 0x0008ADC0u, "keyed_entry12_lookup_second", sub_0008ADC0, arrays_glue_keyed_entry12_lookup_second, RET_INT, arrays_writes_keyed_entry12_lookup },
    { 0x0007B180u, "named_pair_lookup", sub_0007B180, arrays_glue_named_pair_lookup, RET_INT, arrays_writes_named_pair_lookup },
    { 0x0007B2C0u, "named_flags_total", sub_0007B2C0, arrays_glue_named_flags_total, RET_INT, arrays_writes_named_flags_total },
    { 0x0007B380u, "named_flags_construct", sub_0007B380, arrays_glue_named_flags_construct, RET_INT, arrays_writes_named_flags_construct },
    { 0x000F8DE0u, "inline_dword_array_append", sub_000F8DE0, containers_glue_inline_dword_array_append, RET_INT, containers_writes_inline_dword_array_append },
    { 0x0001AAD0u, "random_pick_for_key", sub_0001AAD0, arrays_glue_random_pick_for_key, RET_INT, arrays_writes_random_pick_for_key },
    { 0x000CB260u, "take_value_from_source", sub_000CB260, objects_glue_take_value_from_source, RET_AL, objects_writes_take_value_from_source },
    { 0x000BA090u, "oriented_object_construct", sub_000BA090, matrix_glue_oriented_object_construct, RET_INT, matrix_writes_oriented_object_construct },
    { 0x000BA340u, "body_radius_update", sub_000BA340, matrix_glue_body_radius_update, RET_VOID, objects_writes_decline },
    { 0x000C0CB0u, "oriented_object_plain_construct", sub_000C0CB0, matrix_glue_oriented_object_plain_construct, RET_INT, matrix_writes_oriented_object_plain_construct },
    { 0x000C21C0u, "oriented_object_231c88_construct", sub_000C21C0, matrix_glue_oriented_object_231c88_construct, RET_INT, matrix_writes_oriented_object_plain_construct },
    { 0x000C2860u, "oriented_object_with_units_construct", sub_000C2860, matrix_glue_oriented_object_with_units_construct, RET_INT, matrix_writes_oriented_object_with_units_construct },
    { 0x001A99A0u, "string_table_find", sub_001A99A0, string_table_glue_find, RET_INT, hash_writes_none },
    { 0x001A9A20u, "string_table_lookup", sub_001A9A20, string_table_glue_lookup, RET_INT, string_table_writes_lookup },
    { 0x00188B40u, "string_table_holder_lookup", sub_00188B40, string_table_glue_holder_lookup, RET_INT, string_table_writes_lookup },
    { 0x000D7990u, "quat_to_rotation_rows", sub_000D7990, matrix_glue_quat_to_rotation_rows, RET_VOID, matrix_writes_quat_to_rotation_rows },
    { 0x000D6AE0u, "placement_set", sub_000D6AE0, matrix_glue_placement_set, RET_INT, matrix_writes_placement_set },
    { 0x00080E50u, "clip_for_state", sub_00080E50, objects_glue_clip_for_state, RET_INT, objects_writes_none },
    { 0x000A7130u, "element8_make_room", sub_000A7130, containers_glue_element8_make_room, RET_INT, containers_writes_element8_make_room },
    { 0x0009E1A0u, "tagged20_make_room", sub_0009E1A0, containers_glue_tagged20_make_room, RET_VOID, containers_writes_tagged20_make_room },
    { 0x000923C0u, "element12_make_room", sub_000923C0, containers_glue_element12_make_room, RET_INT, containers_writes_element12_make_room },
    { 0x0010D490u, "true_1arg_10d490", sub_0010D490, small_glue_true_1arg_10d490, RET_INT, small_writes_none },
    { 0x000E01D0u, "true_2args", sub_000E01D0, small_glue_true_2args, RET_AL, small_writes_none },
    { 0x000FC330u, "wanted_fraction_set", sub_000FC330, small_glue_wanted_fraction_set, RET_VOID, small_writes_wanted_fraction_set },
    { 0x000FF100u, "first_dword", sub_000FF100, small_glue_first_dword, RET_INT, small_writes_none },
    { 0x000FF270u, "dword_table_2584f8", sub_000FF270, small_glue_dword_table_2584f8, RET_INT, small_writes_none },
    { 0x00128B10u, "object_field_24", sub_00128B10, small_glue_object_field_24, RET_INT, small_writes_none },
    { 0x00163D00u, "object_field_24_increment", sub_00163D00, small_glue_object_field_24_increment, RET_VOID, small_writes_object_field_24_increment },
    { 0x00181320u, "object_field_0c", sub_00181320, small_glue_object_field_0c, RET_INT, small_writes_none },
    { 0x0003A400u, "set_vtable_228a60", sub_0003A400, small_glue_set_vtable_228a60, RET_INT, small_writes_set_vtable_228a60 },
    { 0x000C08F0u, "object_field_2c_set", sub_000C08F0, small_glue_object_field_2c_set, RET_INT, small_writes_object_field_2c_set },
    { 0x000D0430u, "object_field_50_set", sub_000D0430, small_glue_object_field_50_set, RET_INT, small_writes_object_field_50_set },
    { 0x0004DAB0u, "first_dword_set", sub_0004DAB0, small_glue_first_dword_set, RET_INT, small_writes_first_dword_set },
    { 0x000D2260u, "two_references_clear", sub_000D2260, small_glue_two_references_clear, RET_INT, small_writes_two_references_clear },
    { 0x001A98A0u, "string_table_third_array_entry", sub_001A98A0, string_table_glue_third_array_entry, RET_INT, hash_writes_none },
    { 0x001A98C0u, "string_table_next_used_slot", sub_001A98C0, string_table_glue_next_used_slot, RET_INT, hash_writes_none },
    { 0x000D83A0u, "copy_block", sub_000D83A0, memstr_glue_copy_block, RET_INT, memstr_writes_copy_block },
    { 0x000D3910u, "map_insert_nonzero", sub_000D3910, arrays_glue_map_insert_nonzero, RET_INT, arrays_writes_map_insert_nonzero },
    { 0x00182AA0u, "target_holder_construct", sub_00182AA0, small_glue_target_holder_construct, RET_INT, small_writes_target_holder_construct },
    { 0x00094CB0u, "seven_dwords_clear", sub_00094CB0, small_glue_seven_dwords_clear, RET_INT, small_writes_seven_dwords_clear },
    { 0x00111AF0u, "optional_record_copy", sub_00111AF0, objects_glue_optional_record_copy, RET_AL, objects_writes_optional_record_copy },
    { 0x0003BF50u, "value_commit_or_release", sub_0003BF50, objects_glue_value_commit_or_release, RET_INT, objects_writes_value_commit_or_release },
    { 0x000E31B0u, "hash_contains", sub_000E31B0, hash_glue_contains, RET_AL, hash_writes_none },
    { 0x0010DB30u, "vertex_part2_end", sub_0010DB30, vertex_glue_vertex_part2_end, RET_INT, objects_writes_none },
    { 0x0010DD70u, "vertex_part6_store", sub_0010DD70, vertex_glue_vertex_part6_store, RET_VOID, vertex_writes_vertex_part6_store },
    { 0x0010DCC0u, "format_set_one", sub_0010DCC0, vertex_glue_format_set_one, RET_INT, vertex_writes_format_set_one },
    { 0x000E6340u, "handle_object_span", sub_000E6340, handles_glue_handle_object_span, RET_INT, handles_writes_handle_object_span },
    { 0x000C83B0u, "solid_properties_block_reset", sub_000C83B0, matrix_glue_solid_properties_block_reset, RET_INT, matrix_writes_solid_properties_block_reset },
    { 0x001139E0u, "counted_table_erase", sub_001139E0, hash_glue_counted_table_erase, RET_INT, hash_writes_counted_table_erase },
    { 0x00113960u, "counted_table_owner_destroy_table", sub_00113960, hash_glue_counted_table_owner_destroy_table, RET_VOID, hash_writes_counted_table_owner_destroy_table },
    { 0x00119AC0u, "counted_table_delete_objects", sub_00119AC0, hash_glue_counted_table_delete_objects, RET_VOID, hash_writes_decline },
    { 0x001102D0u, "keyed_objects_remove", sub_001102D0, hash_glue_keyed_objects_remove, RET_VOID, hash_writes_keyed_objects_remove },
    { 0x00110430u, "keyed_objects_add", sub_00110430, hash_glue_keyed_objects_add, RET_VOID, hash_writes_keyed_objects_add },
    { 0x0011CC90u, "table_key_pair_erase", sub_0011CC90, hash_glue_table_key_pair_erase, RET_INT, hash_writes_table_key_pair_erase },
    { 0x000E2680u, "link_tree_fix", sub_000E2680, lists_glue_link_tree_fix, RET_INT, lists_writes_link_tree_fix },
    { 0x00021E10u, "node_group_set_flag20", sub_00021E10, objects_glue_node_group_set_flag20, RET_INT, objects_writes_node_group_set_flag20 },
    { 0x00115D00u, "hash_value_full_probe", sub_00115D00, hash_glue_value_full_probe, RET_INT, hash_writes_none },
    { 0x000810F0u, "sorted_map_find", sub_000810F0, arrays_glue_sorted_map_find, RET_INT, arrays_writes_sorted_map_find },
    { 0x000811A0u, "sorted_map_insert", sub_000811A0, arrays_glue_sorted_map_insert, RET_INT, arrays_writes_sorted_map_insert },
    { 0x000F9300u, "pair_set_add_subtree", sub_000F9300, containers_glue_pair_set_add_subtree, RET_VOID, containers_writes_pair_set_add_subtree },
    { 0x0012AD10u, "node_first_attribute", sub_0012AD10, containers_glue_node_first_attribute, RET_INT, small_writes_none },
    { 0x00129A90u, "node_id_remove", sub_00129A90, containers_glue_node_id_remove, RET_INT, containers_writes_node_id_remove },
    { 0x0012A790u, "node_id_add", sub_0012A790, containers_glue_node_id_add, RET_INT, containers_writes_node_id_add },
    { 0x000EBCC0u, "slot_group_reset", sub_000EBCC0, containers_glue_slot_group_reset, RET_INT, containers_writes_slot_group_reset },
    { 0x000EBD40u, "draw_slot_state_reset", sub_000EBD40, containers_glue_draw_slot_state_reset, RET_INT, containers_writes_draw_slot_state_reset },
    { 0x000CB2C0u, "object_has_sink_slot", sub_000CB2C0, objects_glue_object_has_sink_slot, RET_AL, objects_writes_none },
    { 0x000E7A30u, "entry_list_take_chain", sub_000E7A30, lists_glue_entry_list_take_chain, RET_INT, lists_writes_entry_list_take_chain },
    { 0x000E7B80u, "chain_holder_empty", sub_000E7B80, lists_glue_chain_holder_empty, RET_INT, lists_writes_chain_holder_empty },
    { 0x000E7B30u, "entry_chain_owner_destroy", sub_000E7B30, lists_glue_entry_chain_owner_destroy, RET_INT, lists_writes_entry_chain_owner_destroy },
    { 0x000F5B70u, "entry_chain_owner_delete", sub_000F5B70, lists_glue_entry_chain_owner_delete, RET_INT, lists_writes_entry_chain_owner_delete },
    { 0x00113970u, "key_allocator_next", sub_00113970, hash_glue_key_allocator_next, RET_INT, hash_writes_key_allocator_next },
    { 0x0008A540u, "sorted_pairs_find", sub_0008A540, arrays_glue_sorted_pairs_find, RET_INT, arrays_writes_sorted_map_find },
    { 0x000C2A70u, "rotated_body_accumulate", sub_000C2A70, matrix_glue_rotated_body_accumulate, RET_INT, matrix_writes_rotated_body_accumulate },
    { 0x000C2DE0u, "motion_before_solving", sub_000C2DE0, matrix_glue_motion_before_solving, RET_INT, matrix_writes_motion_before_solving },
    { 0x000C2FA0u, "motion_after_solving", sub_000C2FA0, matrix_glue_motion_after_solving, RET_INT, matrix_writes_motion_after_solving },
    { 0x00163D30u, "byte_swap_record_convert", sub_00163D30, small_glue_byte_swap_record_convert, RET_INT, small_writes_byte_swap_record_convert },
    { 0x000F2C30u, "grid_collect_objects", sub_000F2C30, objects_glue_grid_collect_objects, RET_VOID, objects_writes_grid_collect_objects },
    { 0x000D9120u, "chain_radix_sort", sub_000D9120, lists_glue_chain_radix_sort, RET_INT, lists_writes_chain_radix_sort },
    { 0x001720E0u, "point_plane_from_points", sub_001720E0, matrix_glue_point_plane_from_points, RET_VOID, matrix_writes_point_plane_from_points },
    { 0x001009A0u, "successor", sub_001009A0, small_glue_successor, RET_INT, small_writes_none },
    { 0x0011EFA0u, "embedded_block_address", sub_0011EFA0, small_glue_embedded_block_address, RET_INT, small_writes_none },
    { 0x00018A70u, "first_slot_flagged", sub_00018A70, arrays_glue_first_slot_flagged, RET_INT, leaves_writes_none },
    { 0x0012C630u, "source_flag_set", sub_0012C630, objects_glue_source_flag_set, RET_INT, objects_writes_none },
    { 0x00135660u, "held_source_flag_set", sub_00135660, objects_glue_held_source_flag_set, RET_INT, objects_writes_none },
    { 0x000B0DA0u, "saved_pair_set", sub_000B0DA0, small_glue_saved_pair_set, RET_VOID, small_writes_saved_pair_set },
    { 0x000D0AA0u, "global_2789ac", sub_000D0AA0, small_glue_global_2789ac, RET_INT, small_writes_none },
    { 0x00114740u, "cleared_pair_clear", sub_00114740, small_glue_cleared_pair_clear, RET_VOID, small_writes_cleared_pair },
    { 0x0007E6A0u, "flag_15c", sub_0007E6A0, small_glue_flag_15c, RET_INT, small_writes_none },
    { 0x000A7450u, "field_84_clear", sub_000A7450, small_glue_field_84_clear, RET_VOID, small_writes_field_84_clear },
    { 0x000FC600u, "vec2_lerp_to", sub_000FC600, vecmath_glue_vec2_lerp_to, RET_INT, vecmath_writes_arg0_vec2 },
    { 0x000FA330u, "vec4_track_value", sub_000FA330, vecmath_glue_vec4_track_value, RET_INT, vecmath_writes_arg0_vec4 },
    { 0x000FA3D0u, "turning_track_advance", sub_000FA3D0, vecmath_glue_turning_track_advance, RET_AL, vecmath_writes_turning_track_advance },
    { 0x00060740u, "vec2_track_value", sub_00060740, vecmath_glue_vec2_track_value, RET_INT, vecmath_writes_arg0_vec2 },
    { 0x00060C10u, "bouncing_track_step", sub_00060C10, vecmath_glue_bouncing_track_step, RET_AL, vecmath_writes_bouncing_track_step },
    { 0x0006BD10u, "global_24883c_flag", sub_0006BD10, small_glue_global_24883c_flag, RET_INT, small_writes_none },
    { 0x000F8E30u, "inline_array_pop_back", sub_000F8E30, containers_glue_inline_array_pop_back, RET_INT, containers_writes_inline_array_pop_back },
    { 0x000FC620u, "vec4_lerp_to", sub_000FC620, vecmath_glue_vec4_lerp_to, RET_INT, vecmath_writes_arg0_vec4 },
    { 0x000C3700u, "init_c3700", sub_000C3700, classes_glue_init_c3700, RET_INT, classes_writes_init_c3700 },
    { 0x000C00D0u, "body_description_init", sub_000C00D0, classes_glue_body_description_init, RET_INT, classes_writes_body_description_init },
    { 0x00106040u, "setup_find_id", sub_00106040, objects_glue_setup_find_id, RET_AL, objects_writes_setup_find_id },
    { 0x000FBC80u, "const_address_2350f8", sub_000FBC80, small_glue_const_address_2350f8, RET_INT, small_writes_none },
    { 0x000CFE10u, "init_cfe10", sub_000CFE10, classes_glue_init_cfe10, RET_INT, classes_writes_init_cfe10 },
    { 0x000D8210u, "global_250a9c_selected", sub_000D8210, small_glue_global_250a9c_selected, RET_INT, small_writes_none },
    { 0x00121CB0u, "value_04_set", sub_00121CB0, small_glue_value_04_set, RET_INT, small_writes_value_04_set },
    { 0x0015F530u, "dword_quicksort", sub_0015F530, arrays_glue_dword_quicksort, RET_INT, arrays_writes_dword_quicksort },
    { 0x000CF340u, "quat_keys_allocate", sub_000CF340, arrays_glue_quat_keys_allocate, RET_INT, arrays_writes_quat_keys_allocate },
    { 0x000CF000u, "curve_keys_allocate", sub_000CF000, arrays_glue_curve_keys_allocate, RET_INT, arrays_writes_curve_keys_allocate },
    { 0x000CF2F0u, "vec3_keys_allocate", sub_000CF2F0, arrays_glue_vec3_keys_allocate, RET_INT, arrays_writes_vec3_keys_allocate },
    { 0x000CC060u, "track_entries_allocate", sub_000CC060, arrays_glue_track_entries_allocate, RET_VOID, arrays_writes_track_entries_allocate },
    { 0x000E7C90u, "indexed_entries_allocate", sub_000E7C90, arrays_glue_indexed_entries_allocate, RET_INT, arrays_writes_indexed_entries_allocate },
    { 0x00123CC0u, "object_123cc0_init", sub_00123CC0, classes_glue_object_123cc0_init, RET_INT, classes_writes_object_123cc0_init },
    { 0x00123DC0u, "swept_mover_destroy", sub_00123DC0, contact_glue_swept_mover_destroy, RET_VOID, contact_writes_decline },
    { 0x0012A9E0u, "target_field_0c", sub_0012A9E0, small_glue_target_field_0c, RET_INT, small_writes_none },
    { 0x00038750u, "dword_array_clear", sub_00038750, arrays_glue_dword_array_clear, RET_INT, arrays_writes_dword_array_clear },
    { 0x001210B0u, "init_1210b0", sub_001210B0, classes_glue_init_1210b0, RET_INT, classes_writes_init_1210b0 },
    { 0x000BA020u, "word_0a_signed", sub_000BA020, small_glue_word_0a_signed, RET_INT, small_writes_none },
    { 0x000BA010u, "word_0a_unsigned", sub_000BA010, small_glue_word_0a_unsigned, RET_INT, small_writes_none },
    { 0x0011BA70u, "target_field_04", sub_0011BA70, small_glue_target_field_04, RET_INT, small_writes_none },
    { 0x000E0110u, "record_0110_init", sub_000E0110, classes_glue_record_0110_init, RET_INT, classes_writes_record_0110_init },
    { 0x000E5830u, "grid_scene_delete", sub_000E5830, classes_glue_grid_scene_delete, RET_INT, classes_writes_decline },
    { 0x000E5950u, "record_0110_create", sub_000E5950, classes_glue_record_0110_create, RET_INT, classes_writes_record_0110_create },
    { 0x000E32E0u, "class_234308_create", sub_000E32E0, classes_glue_class_234308_create, RET_INT, classes_writes_class_234308_create },
    { 0x000E0C60u, "class_23408c_create", sub_000E0C60, classes_glue_class_23408c_create, RET_INT, classes_writes_class_23408c_create },
    { 0x000E95D0u, "class_234b8c_create", sub_000E95D0, classes_glue_class_234b8c_create, RET_INT, classes_writes_class_234b8c_create },
    { 0x000E0CF0u, "class_2340c8_create", sub_000E0CF0, classes_glue_class_2340c8_create, RET_INT, classes_writes_class_2340c8_create },
    { 0x000E1240u, "class_2341e4_create", sub_000E1240, classes_glue_class_2341e4_create, RET_INT, classes_writes_class_2341e4_create },
    { 0x000E1290u, "class_234220_create", sub_000E1290, classes_glue_class_234220_create, RET_INT, classes_writes_class_234220_create },
    { 0x000E9740u, "class_234cbc_create", sub_000E9740, classes_glue_class_234cbc_create, RET_INT, classes_writes_class_234cbc_create },
    { 0x000E96F0u, "class_234c8c_create", sub_000E96F0, classes_glue_class_234c8c_create, RET_INT, classes_writes_class_234c8c_create },
    { 0x001A2C50u, "class_2400a4_create", sub_001A2C50, classes_glue_class_2400a4_create, RET_INT, classes_writes_class_2400a4_create },
    { 0x00112EA0u, "field_14", sub_00112EA0, small_glue_field_14, RET_INT, small_writes_none },
    { 0x000678B0u, "inline_array56_erase", sub_000678B0, containers_glue_inline_array56_erase, RET_INT, containers_writes_inline_array56_erase },
    { 0x00132040u, "global_286884_field_04", sub_00132040, small_glue_global_286884_field_04, RET_INT, small_writes_none },
    { 0x00121810u, "init_121810", sub_00121810, classes_glue_init_121810, RET_INT, classes_writes_init_121810 },
    { 0x000C4B20u, "init_c4b20", sub_000C4B20, classes_glue_init_c4b20, RET_INT, classes_writes_init_c4b20 },
    { 0x0008B120u, "sorted_key_value_insert", sub_0008B120, containers_glue_sorted_key_value_insert, RET_INT, containers_writes_sorted_value_key_insert },
    { 0x0008B230u, "sorted_pair_insert_unless_empty", sub_0008B230, containers_glue_sorted_pair_insert_unless_empty, RET_INT, containers_writes_sorted_pair_insert_unless_empty },
    { 0x0008B260u, "sorted_record12_upsert", sub_0008B260, containers_glue_sorted_record12_upsert, RET_INT, containers_writes_sorted_record12_upsert },
    { 0x00089A70u, "debug_format_wide", sub_00089A70, memstr_glue_debug_format_wide, RET_INT, memstr_writes_debug_format_wide },
    { 0x00097F40u, "handle_object_construct", sub_00097F40, objects_glue_handle_object_construct, RET_INT, objects_writes_handle_object_construct },
    { 0x00099040u, "construct_22f328", sub_00099040, objects_glue_construct_22f328, RET_INT, objects_writes_construct_22f328 },
    { 0x000A4F60u, "ability_class_4_construct", sub_000A4F60, objects_glue_ability_class_4_construct, RET_INT, objects_writes_ability_class_4_construct },
    { 0x000A2C90u, "ability_class_3_construct", sub_000A2C90, objects_glue_ability_class_3_construct, RET_INT, objects_writes_ability_class_3_construct },
    { 0x000A2570u, "ability_class_2_construct", sub_000A2570, objects_glue_ability_class_2_construct, RET_INT, objects_writes_ability_class_2_construct },
    { 0x0009D000u, "ability_class_1_construct", sub_0009D000, objects_glue_ability_class_1_construct, RET_INT, objects_writes_ability_class_1_construct },
    { 0x000DA910u, "object_signal_event", sub_000DA910, objects_glue_object_signal_event, RET_INT, objects_writes_object_signal_event },
    { 0x000980E0u, "tagged_message_dispatch", sub_000980E0, containers_glue_tagged_message_dispatch, RET_INT, containers_writes_tagged_message_dispatch },
    { 0x00092EC0u, "camera_array_update", sub_00092EC0, geometry_glue_camera_array_update, RET_INT, geometry_writes_camera_array_update },
    { 0x00092DB0u, "curved_row_points_lay", sub_00092DB0, geometry_glue_curved_row_points_lay, RET_VOID, geometry_writes_curved_row_points_lay },
    { 0x00092D10u, "curved_row_curve_set", sub_00092D10, geometry_glue_curved_row_curve_set, RET_VOID, geometry_writes_curved_row_curve_set },
    { 0x0009B740u, "camera_ring_update", sub_0009B740, geometry_glue_camera_ring_update, RET_INT, geometry_writes_camera_ring_update },
    { 0x000D7490u, "matrix_block_build60", sub_000D7490, matrix_glue_block60_build, RET_INT, matrix_writes_block60_build },
    { 0x000C22F0u, "base_vtable_set", sub_000C22F0, classes_glue_base_vtable_set, RET_INT, classes_writes_base_vtable_set },
    { 0x001345F0u, "inline_array56_clear", sub_001345F0, containers_glue_inline_array56_clear, RET_INT, containers_writes_inline_array56_clear },
    { 0x00164070u, "construct_child_of_parent", sub_00164070, classes_glue_construct_child_of_parent, RET_INT, classes_writes_construct_child_of_parent },
    { 0x000D2350u, "volume_millibels", sub_000D2350, sounds_glue_volume_millibels, RET_ST0, sounds_writes_volume_millibels },
    { 0x000D22D0u, "volume_from_millibels", sub_000D22D0, sounds_glue_volume_from_millibels, RET_ST0, sounds_writes_volume_from_millibels },
    { 0x000D2D50u, "streamed_sound_goes_on", sub_000D2D50, sounds_glue_streamed_sound_goes_on, RET_AL, sounds_writes_decline },
    { 0x000D31D0u, "streamed_sound_delete", sub_000D31D0, sounds_glue_streamed_sound_delete, RET_INT, sounds_writes_decline },
    { 0x000D2D30u, "streamed_sound_flush", sub_000D2D30, sounds_glue_streamed_sound_flush, RET_VOID, sounds_writes_decline },
    { 0x000D28D0u, "buffer_voice_stop", sub_000D28D0, sounds_glue_buffer_voice_stop, RET_VOID, sounds_writes_decline },
    { 0x000D2910u, "buffer_voice_is_busy", sub_000D2910, sounds_glue_buffer_voice_is_busy, RET_INT, sounds_writes_decline },
    { 0x000D2940u, "buffer_voice_construct", sub_000D2940, sounds_glue_buffer_voice_construct, RET_INT, sounds_writes_decline },
    { 0x000D2A10u, "buffer_voice_start", sub_000D2A10, sounds_glue_buffer_voice_start, RET_VOID, sounds_writes_decline },
    { 0x000D2B00u, "buffer_voice_update", sub_000D2B00, sounds_glue_buffer_voice_update, RET_VOID, sounds_writes_decline },
    { 0x000D3030u, "stream_voice_update", sub_000D3030, sounds_glue_stream_voice_update, RET_VOID, sounds_writes_decline },
    { 0x000D2BD0u, "buffer_voice_delete", sub_000D2BD0, sounds_glue_buffer_voice_delete, RET_INT, sounds_writes_decline },
    { 0x000D2C40u, "stream_voice_start", sub_000D2C40, sounds_glue_stream_voice_start, RET_VOID, sounds_writes_decline },
    { 0x000D2E70u, "stream_voice_construct", sub_000D2E70, sounds_glue_stream_voice_construct, RET_INT, sounds_writes_decline },
    { 0x000D0460u, "voice_give_back", sub_000D0460, sounds_glue_voice_give_back, RET_VOID, sounds_writes_decline },
    { 0x000D04C0u, "voice_take", sub_000D04C0, sounds_glue_voice_take, RET_INT, sounds_writes_decline },
    { 0x000D3CF0u, "placed_zone_holds", sub_000D3CF0, sounds_glue_placed_zone_holds, RET_INT, sounds_writes_placed_zone_holds },
    { 0x000D35D0u, "placed_sounds_hear", sub_000D35D0, sounds_glue_placed_sounds_hear, RET_VOID, sounds_writes_decline },
    { 0x000D1770u, "sound_scripts_register", sub_000D1770, sounds_glue_scripts_register, RET_VOID, sounds_writes_decline },
    { 0x00062E30u, "follow_focus", sub_00062E30, lists_glue_follow_focus, RET_VOID, lists_writes_follow_focus },
    { 0x000F79E0u, "noise_smooth", sub_000F79E0, geometry_glue_noise_smooth, RET_VOID, geometry_writes_noise_smooth },
    { 0x000F8040u, "spheres_touching_region", sub_000F8040, geometry_glue_spheres_touching_region, RET_VOID, geometry_writes_spheres_touching_region },
    { 0x00086540u, "tint_parts_from_element", sub_00086540, objects_glue_tint_parts_from_element, RET_VOID, objects_writes_tint_parts_from_element },
    { 0x00172430u, "plane_set_rebuild", sub_00172430, matrix_glue_plane_set_rebuild, RET_VOID, matrix_writes_plane_set_rebuild },
    { 0x00171160u, "search_hull_construct", sub_00171160, matrix_glue_search_hull_construct, RET_INT, matrix_writes_search_hull_construct },
    { 0x0007E490u, "part_plus_owner_sum", sub_0007E490, small_glue_part_plus_owner_sum, RET_ST0, small_writes_none },
    { 0x000E1730u, "copy_scaling_3x3", sub_000E1730, matrix_glue_copy_scaling_3x3, RET_INT, matrix_writes_copy_scaling_3x3 },
    { 0x00060260u, "field_0x128", sub_00060260, small_glue_field_0x128, RET_INT, small_writes_none },
    { 0x0003C650u, "forward_to_empty_method", sub_0003C650, small_glue_forward_to_empty_method, RET_INT, small_writes_none },
    { 0x0005A530u, "forward_to_sounds_20", sub_0005A530, small_glue_forward_to_sounds_20, RET_INT, small_writes_forward_to_sounds },
    { 0x0005A540u, "forward_to_sounds_24", sub_0005A540, small_glue_forward_to_sounds_24, RET_INT, small_writes_forward_to_sounds },
    { 0x001A6380u, "world_box_of_extent_and_point", sub_001A6380, matrix_glue_world_box_of_extent_and_point, RET_INT, matrix_writes_world_box_of_extent_and_point },
    { 0x001A00C0u, "command_append_c9fcfe2a", sub_001A00C0, view_glue_command_append_c9fcfe2a, RET_INT, view_writes_command_append },
    { 0x001A0110u, "command_append_571ff221", sub_001A0110, view_glue_command_append_571ff221, RET_INT, view_writes_command_append },
    { 0x001A0160u, "window_view_end", sub_001A0160, view_glue_window_view_end, RET_INT, view_writes_window_view_end },
    { 0x0019FE80u, "window_pixels", sub_0019FE80, view_glue_window_pixels, RET_INT, view_writes_window_pixels },
    { 0x000F89A0u, "screen_rect_draw", sub_000F89A0, view_glue_screen_rect_draw, RET_VOID, view_writes_decline },
    { 0x000B0F90u, "loose_quads_draw", sub_000B0F90, view_glue_loose_quads_draw, RET_VOID, view_writes_decline },
    { 0x0005FF00u, "overlay_draw_if_on", sub_0005FF00, view_glue_overlay_draw_if_on, RET_VOID, view_writes_decline },
    { 0x00060890u, "round_map_mark", sub_00060890, view_glue_round_map_mark, RET_VOID, view_writes_decline },
    { 0x000F70D0u, "nested_draw", sub_000F70D0, view_glue_nested_draw, RET_VOID, view_writes_decline },
    { 0x001A02D0u, "window_view_begin", sub_001A02D0, view_glue_window_view_begin, RET_VOID, view_writes_window_view_begin },
    { 0x00108070u, "source_element_count", sub_00108070, objects_glue_source_element_count, RET_INT, small_writes_none },
    { 0x001080D0u, "source_element_at", sub_001080D0, objects_glue_source_element_at, RET_INT, small_writes_none },
    { 0x0007D430u, "forward_to_child_24_has_8", sub_0007D430, small_glue_forward_to_child_24_has_8, RET_INT, small_writes_none },
    { 0x00144810u, "array_shift_copy_phases", sub_00144810, memory_glue_array_shift_copy_phases, RET_INT, memory_writes_array_shift_copy_phases },
    { 0x000B2197u, "signed_index_bias", sub_000B2197, small_glue_signed_index_bias, RET_INT, small_writes_none },
    { 0x0014358Bu, "mat4_multiply_sse_entry", sub_0014358B, matrix_glue_multiply_sse_entry, RET_INT, matrix_writes_multiply_sse_entry },
    { 0x0013B5A0u, "x87_fprem_reduce", sub_0013B5A0, small_glue_x87_fprem_reduce, RET_ST0, small_writes_none },
    { 0x0019FC90u, "range_value_lookup", sub_0019FC90, small_glue_range_value_lookup, RET_INT, small_writes_none },
    { 0x0013F53Cu, "x87_exp2_in_place", sub_0013F53C, small_glue_x87_exp2_in_place, RET_ST0, small_writes_none },
    { 0x0019FC50u, "remove_range_record", sub_0019FC50, small_glue_remove_range_record, RET_INT, small_writes_remove_range_record },
    { 0x0019FC00u, "find_record_and_increment", sub_0019FC00, small_glue_find_record_and_increment, RET_INT, small_writes_find_record_and_increment },
    { 0x00081C80u, "special_value_lookup", sub_00081C80, small_glue_special_value_lookup, RET_INT, small_writes_none },
    { 0x0019F410u, "weighted_table_value", sub_0019F410, small_glue_weighted_table_value, RET_INT, small_writes_none },
    { 0x00197A50u, "linked_float_lookup", sub_00197A50, small_glue_linked_float_lookup, RET_INT, small_writes_none },
    { 0x00198910u, "accumulate_weighted_value", sub_00198910, small_glue_accumulate_weighted_value, RET_INT, small_writes_accumulate_weighted_value },
    { 0x001913F0u, "append_indexed_value", sub_001913F0, small_glue_append_indexed_value, RET_INT, small_writes_append_indexed_value },
    { 0x00190B00u, "remove_span_entry", sub_00190B00, small_glue_remove_span_entry, RET_INT, small_writes_remove_span_entry },
    { 0x00197670u, "mix_byte_stream", sub_00197670, small_glue_mix_byte_stream, RET_INT, small_writes_none },
    { 0x00076DA0u, "embedded_child_address", sub_00076DA0, small_glue_embedded_child_address, RET_INT, small_writes_none },
    { 0x00076DB0u, "sub_object_70_address", sub_00076DB0, small_glue_sub_object_70_address, RET_INT, small_writes_none },
    { 0x000FD1D0u, "table_owner_b0_get_value", sub_000FD1D0, hash_glue_table_owner_b0_get_value, RET_INT, small_writes_none },
    { 0x000D7040u, "sphere_touches_oriented_box", sub_000D7040, geometry_glue_sphere_touches_oriented_box, RET_AL, small_writes_none },
    { 0x0004F540u, "always_false", sub_0004F540, small_glue_always_false, RET_INT, small_writes_none },
    { 0x000508A0u, "byte_c4", sub_000508A0, small_glue_byte_c4, RET_INT, small_writes_none },
    { 0x000508F0u, "linked_flag_bit9_when_run_out", sub_000508F0, small_glue_linked_flag_bit9_when_run_out, RET_INT, small_writes_none },
    { 0x00029A00u, "field_0x04_word", sub_00029A00, small_glue_field_0x04_word, RET_INT, small_writes_none },
    { 0x000122C0u, "owner_of_sub_bc", sub_000122C0, small_glue_owner_of_sub_bc, RET_INT, small_writes_none },
    { 0x00012050u, "holds_nothing_at_14", sub_00012050, small_glue_holds_nothing_at_14, RET_INT, small_writes_none },
    { 0x000122D0u, "body_interface_of_owner", sub_000122D0, small_glue_body_interface_of_owner, RET_INT, small_writes_none },
    { 0x000435D0u, "body_interface_of", sub_000435D0, small_glue_body_interface_of, RET_INT, small_writes_none },
    { 0x00016F00u, "pedestrian_byte_c5", sub_00016F00, small_glue_pedestrian_byte_c5, RET_INT, small_writes_none },
    { 0x00016F10u, "character_mark_is_set", sub_00016F10, small_glue_character_mark_is_set, RET_INT, small_writes_none },
    { 0x000174F0u, "pedestrian_class_string", sub_000174F0, small_glue_pedestrian_class_string, RET_INT, small_writes_none },
    { 0x00018A30u, "character_has_clip_choice", sub_00018A30, small_glue_character_has_clip_choice, RET_INT, small_writes_character_has_clip_choice },
    { 0x00013630u, "checked_reference_holds", sub_00013630, small_glue_checked_reference_holds, RET_AL, small_writes_checked_reference_holds },
    { 0x0011AB50u, "object_group_place", sub_0011AB50, objects_glue_object_group_place, RET_INT, objects_writes_object_group_place },
    { 0x0011AA00u, "part_group_move", sub_0011AA00, objects_glue_part_group_move, RET_VOID, objects_writes_decline },
    { 0x0011AC20u, "part_group_switch", sub_0011AC20, objects_glue_part_group_switch, RET_VOID, objects_writes_decline },
    { 0x0011B720u, "part_group_take_apart", sub_0011B720, objects_glue_part_group_take_apart, RET_VOID, objects_writes_decline },
    { 0x0011B560u, "part_group_start_anew", sub_0011B560, objects_glue_part_group_start_anew, RET_VOID, objects_writes_decline },
    { 0x0011BE30u, "effect_group_set", sub_0011BE30, objects_glue_effect_group_set, RET_VOID, objects_writes_decline },
    { 0x0011D2C0u, "part_base_destroy", sub_0011D2C0, objects_glue_part_base_destroy, RET_VOID, objects_writes_decline },
    { 0x0011BA80u, "resource_user_ask", sub_0011BA80, objects_glue_resource_user_ask, RET_VOID, objects_writes_decline },
    { 0x0011DD80u, "class_235f38_destroy", sub_0011DD80, objects_glue_class_235f38_destroy, RET_VOID, objects_writes_decline },
    { 0x0011DEB0u, "object_set_up_from_record", sub_0011DEB0, objects_glue_object_set_up_from_record, RET_VOID, objects_writes_decline },
    { 0x000922E0u, "script_spawn_table_make", sub_000922E0, objects_glue_script_spawn_table_make, RET_VOID, objects_writes_decline },
    { 0x00097560u, "script_thought_methods_add", sub_00097560, objects_glue_script_thought_methods_add, RET_VOID, objects_writes_decline },
    { 0x00095630u, "script_methods_22f104_add", sub_00095630, objects_glue_script_methods_22f104_add, RET_VOID, objects_writes_decline },
    { 0x0008DEE0u, "script_methods_22eea8_add", sub_0008DEE0, objects_glue_script_methods_22eea8_add, RET_VOID, objects_writes_decline },
    { 0x000F4700u, "spread_diagonals", sub_000F4700, geometry_glue_spread_diagonals, RET_INT, geometry_writes_spread_diagonals },
    { 0x000F4880u, "ripple_height", sub_000F4880, geometry_glue_ripple_height, RET_ST0, geometry_writes_ripple_height },
    { 0x000F4380u, "ripple_update", sub_000F4380, geometry_glue_ripple_update, RET_VOID, geometry_writes_ripple_update },
    { 0x000AD970u, "stalk_push_from", sub_000AD970, geometry_glue_stalk_push_from, RET_VOID, geometry_writes_stalk_push_from },
    { 0x000AD790u, "stalk_plant", sub_000AD790, geometry_glue_stalk_plant, RET_VOID, geometry_writes_decline },
    { 0x000ADEF0u, "stalks_push_from", sub_000ADEF0, geometry_glue_stalks_push_from, RET_INT, geometry_writes_stalks_push_from },
    { 0x000ABA40u, "insect_update", sub_000ABA40, geometry_glue_insect_update, RET_VOID, geometry_writes_insect_update },
    { 0x000ABDE0u, "swarm_update", sub_000ABDE0, geometry_glue_swarm_update, RET_VOID, objects_writes_decline },
    { 0x000ADC80u, "stalk_patch_update", sub_000ADC80, geometry_glue_stalk_patch_update, RET_VOID, objects_writes_decline },
    { 0x000ADA70u, "stalk_step", sub_000ADA70, geometry_glue_stalk_step, RET_VOID, geometry_writes_stalk_step },
    { 0x0010BCB0u, "search_table_find", sub_0010BCB0, containers_glue_search_table_find, RET_INT, containers_writes_arg0_word },
    { 0x000740F0u, "state_range_find", sub_000740F0, containers_glue_state_range_find, RET_INT, small_writes_none },
    { 0x00074A00u, "state_machine_ask", sub_00074A00, containers_glue_state_machine_ask, RET_AL, objects_writes_decline },
    { 0x00074530u, "waiting_states_step_at_once", sub_00074530, containers_glue_waiting_states_step_at_once, RET_VOID, containers_writes_waiting_state_step },
    { 0x00074290u, "waiting_state_step", sub_00074290, containers_glue_waiting_state_step, RET_VOID, containers_writes_waiting_state_step },
    { 0x00012040u, "owner_of_sub_98_first_word", sub_00012040, small_glue_owner_of_sub_98_first_word, RET_INT, small_writes_none },
    { 0x00171F90u, "search_visible", sub_00171F90, hull_glue_search_visible, RET_INT, hull_writes_search_visible },
    { 0x001722F0u, "search_from_face", sub_001722F0, hull_glue_search_from_face, RET_INT, hull_writes_search_visible },
    { 0x00172060u, "take_faces", sub_00172060, hull_glue_take_faces, RET_INT, hull_writes_take_faces },
    { 0x00172360u, "close_rim", sub_00172360, hull_glue_close_rim, RET_INT, hull_writes_close_rim },
    { 0x0001E700u, "value_key_table_find", sub_0001E700, arrays_glue_value_key_table_find, RET_INT, arrays_writes_value_key_table_find },
    { 0x000DF010u, "pool_take_node", sub_000DF010, lists_glue_pool_take_node, RET_INT, lists_writes_pool_take_node },
    { 0x0003FE00u, "field_0x08_word", sub_0003FE00, small_glue_field_0x08_word, RET_INT, small_writes_none },
    { 0x001361F0u, "owner_probe_value", sub_001361F0, containers_glue_owner_probe_value, RET_INT, small_writes_none },
    { 0x0001ED30u, "value_key_table_lower_bound", sub_0001ED30, arrays_glue_value_key_table_lower_bound, RET_INT, arrays_writes_value_key_table_lower_bound },
    { 0x00110A70u, "listed_kind_flag_or_absent", sub_00110A70, lists_glue_listed_kind_flag_or_absent, RET_AL, small_writes_none },
    { 0x001109F0u, "listed_kind_finish", sub_001109F0, lists_glue_listed_kind_finish, RET_VOID, lod_writes_decline },
    { 0x000FFA70u, "record_mark_unlisted_slots", sub_000FFA70, records_glue_record_mark_unlisted_slots, RET_INT, records_writes_record_mark_unlisted_slots },
    { 0x000FF090u, "control_pressed_or_repeats", sub_000FF090, records_glue_control_pressed_or_repeats, RET_AL, records_writes_decline },
    { 0x0008A7D0u, "sorted_key_lower_bound", sub_0008A7D0, containers_glue_sorted_key_lower_bound, RET_INT, containers_writes_sorted_key_lower_bound },
    { 0x00115D50u, "record_acquire_a", sub_00115D50, hash_glue_record_acquire_a, RET_INT, hash_writes_record_acquire_a },
    { 0x00115DB0u, "record_acquire_b", sub_00115DB0, hash_glue_record_acquire_b, RET_INT, hash_writes_record_acquire_b },
    { 0x00063E60u, "keyed_object_is_gone", sub_00063E60, hash_glue_keyed_object_is_gone, RET_AL, hash_writes_keyed_object_is_gone },
    { 0x00074000u, "live_object_by_key", sub_00074000, hash_glue_live_object_by_key, RET_INT, hash_writes_none },
    { 0x00074030u, "position_by_key", sub_00074030, hash_glue_position_by_key, RET_INT, hash_writes_decline },
    { 0x000E2630u, "placed_tree_update", sub_000E2630, matrix_glue_placed_tree_update, RET_VOID, matrix_writes_placed_tree_update },
    { 0x0010DB60u, "vertex_first_parts_end", sub_0010DB60, vertex_glue_vertex_first_parts_end, RET_INT, small_writes_none },
    { 0x000FC640u, "timed_track_append", sub_000FC640, vecmath_glue_timed_track_append, RET_AL, vecmath_writes_timed_track_append },
    { 0x001025E0u, "construct_tuned_object", sub_001025E0, objects_glue_construct_tuned_object, RET_INT, objects_writes_construct_tuned_object },
    { 0x000C81D0u, "inertia_rows_add", sub_000C81D0, matrix_glue_inertia_rows_add, RET_INT, matrix_writes_inertia_rows_add },
    { 0x00107D10u, "kind_has_table_entries", sub_00107D10, containers_glue_kind_has_table_entries, RET_AL, small_writes_none },
    { 0x00037CC0u, "signed_key_table_find_28", sub_00037CC0, arrays_glue_signed_key_table_find_28, RET_INT, arrays_writes_signed_key_table_find },
    { 0x00037D40u, "signed_key_table_find_16", sub_00037D40, arrays_glue_signed_key_table_find_16, RET_INT, arrays_writes_signed_key_table_find },
    { 0x0007F370u, "flag_byte_140", sub_0007F370, small_glue_flag_byte_140, RET_INT, small_writes_none },
    { 0x00117310u, "flags_a8_set_10", sub_00117310, small_glue_flags_a8_set_10, RET_VOID, small_writes_flags_a8 },
    { 0x000B7360u, "const_minus_1", sub_000B7360, small_glue_const_minus_1, RET_INT, small_writes_none },
    { 0x000C1730u, "const_2", sub_000C1730, small_glue_const_2, RET_INT, small_writes_none },
    { 0x000990D0u, "byte_field_34", sub_000990D0, small_glue_byte_field_34, RET_INT, small_writes_none },
    { 0x0012B880u, "dword_field_18", sub_0012B880, small_glue_dword_field_18, RET_INT, small_writes_none },
    { 0x000C2850u, "const_0x80", sub_000C2850, small_glue_const_0x80, RET_INT, small_writes_none },
    { 0x000CFD30u, "clear_field_4", sub_000CFD30, small_glue_clear_field_4, RET_VOID, small_writes_clear_field_4 },
    { 0x000CFD90u, "construct_232a6c", sub_000CFD90, small_glue_construct_232a6c, RET_INT, small_writes_construct_232a6c },
    { 0x000DB290u, "record_set_message_slot", sub_000DB290, small_glue_record_set_message_slot, RET_INT, small_writes_none },
    { 0x00037DC0u, "signed_key_table_find_12", sub_00037DC0, arrays_glue_signed_key_table_find_12, RET_INT, arrays_writes_signed_key_table_find },
    { 0x00037FC0u, "signed_key_table_lower_bound_12", sub_00037FC0, arrays_glue_signed_key_table_lower_bound_12, RET_INT, arrays_writes_signed_key_table_find },
    { 0x00037F30u, "signed_key_table_lower_bound_16", sub_00037F30, arrays_glue_signed_key_table_lower_bound_16, RET_INT, arrays_writes_signed_key_table_find },
    { 0x000CE680u, "keyed_slot_set", sub_000CE680, arrays_glue_keyed_slot_set, RET_INT, arrays_writes_keyed_slot_set },
    { 0x000AB690u, "ring_slot_equal_to", sub_000AB690, arrays_glue_ring_slot_equal_to, RET_INT, arrays_writes_random_pick_for_key },
    { 0x00134390u, "inline_ids_add", sub_00134390, containers_glue_inline_ids_add, RET_INT, containers_writes_inline_ids_add },
    { 0x00123700u, "inline_ids_state_update", sub_00123700, containers_glue_inline_ids_state_update, RET_INT, containers_writes_inline_ids_state_update },
    { 0x0008DA50u, "dword_lists_remove", sub_0008DA50, containers_glue_dword_lists_remove, RET_INT, containers_writes_dword_lists_remove },
    { 0x0011B980u, "reset_11b980", sub_0011B980, classes_glue_reset_11b980, RET_INT, classes_writes_reset_11b980 },
    { 0x0011B7A0u, "part_group_construct", sub_0011B7A0, classes_glue_part_group_construct, RET_INT, classes_writes_part_group_construct },
    { 0x000C7BE0u, "construct_23291c", sub_000C7BE0, classes_glue_construct_23291c, RET_INT, classes_writes_construct_23291c },
    { 0x00102FE0u, "interval_squeeze", sub_00102FE0, objects_glue_interval_squeeze, RET_INT, objects_writes_interval_squeeze },
    { 0x000E4D50u, "object_set_z_axis", sub_000E4D50, matrix_glue_object_set_z_axis, RET_INT, matrix_writes_object_set_z_axis },
    { 0x000E31E0u, "table_250ec4_make_room", sub_000E31E0, hash_glue_table_250ec4_make_room, RET_VOID, hash_writes_table_250ec4_make_room },
    { 0x000FD050u, "table_pair_258424_make_room", sub_000FD050, hash_glue_table_pair_258424_make_room, RET_VOID, hash_writes_table_pair_258424_make_room },
    { 0x000E36F0u, "object_maker_prepare", sub_000E36F0, hash_glue_object_maker_prepare, RET_VOID, hash_writes_decline },
    { 0x000E3590u, "hash_set_value", sub_000E3590, hash_glue_set_value, RET_INT, hash_writes_set_value },
    { 0x000E2FE0u, "hash_get_nested_value", sub_000E2FE0, hash_glue_get_nested_value, RET_INT, hash_writes_get_nested_value },
    { 0x0011CCD0u, "byte_flag_40_set", sub_0011CCD0, small_glue_byte_flag_40_set, RET_VOID, small_writes_byte_flag_40 },
    { 0x00035040u, "byte_flag_7c_clear", sub_00035040, small_glue_byte_flag_7c_clear, RET_VOID, small_writes_byte_flag_7c },
    { 0x0011D550u, "true_0args", sub_0011D550, small_glue_true_0args, RET_INT, small_writes_none },
    { 0x0011C750u, "always_one", sub_0011C750, small_glue_always_one, RET_INT, small_writes_none },
    { 0x00081850u, "inner_value", sub_00081850, small_glue_inner_value, RET_ST0, small_writes_none },
    { 0x00107790u, "single_word_message_init", sub_00107790, small_glue_single_word_message_init, RET_INT, small_writes_single_word_message },
    { 0x000DAA10u, "set_vtable_233a08", sub_000DAA10, small_glue_set_vtable_233a08, RET_INT, small_writes_set_vtable_230c9c },
    { 0x00134400u, "inline_ids_remove", sub_00134400, containers_glue_inline_ids_remove, RET_INT, containers_writes_inline_ids_remove },
    { 0x001058E0u, "crc_category", sub_001058E0, small_glue_crc_category, RET_INT, small_writes_none },
    { 0x00037E30u, "keyed_records_find", sub_00037E30, containers_glue_keyed_records_find, RET_INT, containers_writes_keyed_records },
    { 0x00038050u, "keyed_records_lower_bound", sub_00038050, containers_glue_keyed_records_lower_bound, RET_INT, containers_writes_keyed_records },
    { 0x000674F0u, "init_674f0", sub_000674F0, classes_glue_init_674f0, RET_INT, classes_writes_init_674f0 },
    { 0x00068220u, "class_22afa4_destroy", sub_00068220, memory_glue_class_22afa4_destroy, RET_VOID, objects_writes_decline },
    { 0x00068BB0u, "kept_kinds_step", sub_00068BB0, memory_glue_kept_kinds_step, RET_VOID, objects_writes_decline },
    { 0x00068D10u, "kept_orders_step", sub_00068D10, memory_glue_kept_orders_step, RET_VOID, objects_writes_decline },
    { 0x00068DC0u, "kept_places_step", sub_00068DC0, memory_glue_kept_places_step, RET_VOID, objects_writes_decline },
    { 0x00068A20u, "class_22afa4_init", sub_00068A20, memory_glue_class_22afa4_init, RET_INT, memory_writes_class_22afa4_init },
    { 0x0009D710u, "aim_update", sub_0009D710, hash_glue_aim_update, RET_VOID, hash_writes_decline },
    { 0x000C9810u, "capsule_mass_properties", sub_000C9810, matrix_glue_capsule_mass_properties, RET_INT, objects_writes_decline },
    { 0x000A77F0u, "target_in_sight", sub_000A77F0, hash_glue_target_in_sight, RET_AL, hash_writes_decline },
    { 0x000CC410u, "channel_blend_make", sub_000CC410, animation_glue_channel_blend_make, RET_VOID, animation_writes_decline },
    { 0x000C4F40u, "group_search_move", sub_000C4F40, memory_glue_group_search_move, RET_VOID, memory_writes_decline },
    { 0x000C4430u, "group_step", sub_000C4430, memory_glue_group_step, RET_VOID, memory_writes_decline },
    { 0x000BE910u, "world_groups_join", sub_000BE910, memory_glue_world_groups_join, RET_VOID, memory_writes_decline },
    { 0x000BD480u, "world_search_leave", sub_000BD480, memory_glue_world_search_leave, RET_VOID, memory_writes_decline },
    { 0x000BD2C0u, "world_search_enter", sub_000BD2C0, memory_glue_world_search_enter, RET_VOID, memory_writes_decline },
    { 0x000BAB10u, "body_motion_kind_set", sub_000BAB10, memory_glue_body_motion_kind_set, RET_VOID, memory_writes_decline },
    { 0x000BA750u, "body_construct_full", sub_000BA750, memory_glue_body_construct_full, RET_INT, memory_writes_decline },
    { 0x000C70F0u, "phantom_destruct", sub_000C70F0, memory_glue_phantom_destruct, RET_VOID, memory_writes_decline },
    { 0x000C6B60u, "three_list_object_destruct", sub_000C6B60, memory_glue_three_list_object_destruct, RET_VOID, memory_writes_decline },
    { 0x000BB3F0u, "rigid_body_destruct", sub_000BB3F0, memory_glue_rigid_body_destruct, RET_VOID, memory_writes_decline },
    { 0x000FDF40u, "queue_push_message", sub_000FDF40, lists_glue_queue_push_message, RET_INT, lists_writes_queue_push_message },
    { 0x000DA360u, "construct_2339c0", sub_000DA360, classes_glue_construct_2339c0, RET_INT, classes_writes_construct_2339c0 },
    { 0x00121A70u, "init_121a70", sub_00121A70, classes_glue_init_121a70, RET_INT, classes_writes_init_121810 },
    { 0x0008AE80u, "element12_insert", sub_0008AE80, containers_glue_element12_insert, RET_INT, containers_writes_element12_insert },
    { 0x0008A850u, "keyed_entry12_lower_bound", sub_0008A850, arrays_glue_keyed_entry12_lower_bound, RET_INT, arrays_writes_keyed_entry12_lower_bound },
    { 0x0008B190u, "keyed_entry12_add", sub_0008B190, arrays_glue_keyed_entry12_add, RET_INT, arrays_writes_keyed_entry12_add },
    { 0x0011AAA0u, "tint_group_set", sub_0011AAA0, lists_glue_tint_group_set, RET_INT, lists_writes_tint_group_set },
    { 0x000BA030u, "element_size", sub_000BA030, small_glue_element_size, RET_INT, small_writes_none },
    { 0x000E25B0u, "tree_preorder_next", sub_000E25B0, objects_glue_tree_preorder_next, RET_VOID, objects_writes_tree_preorder_next },
    { 0x0006E240u, "name_classify", sub_0006E240, small_glue_name_classify, RET_INT, small_writes_name_classify },
    { 0x0010BC40u, "object_by_id", sub_0010BC40, hash_glue_object_by_id, RET_INT, hash_writes_none },
    { 0x000A6F60u, "target_ref_resolve", sub_000A6F60, hash_glue_target_ref_resolve, RET_INT, hash_writes_none },
    { 0x000A70A0u, "target_ref_refresh", sub_000A70A0, hash_glue_target_ref_refresh, RET_INT, hash_writes_target_ref_refresh },
    { 0x000A6FD0u, "target_ref_set", sub_000A6FD0, hash_glue_target_ref_set, RET_INT, hash_writes_target_ref_set },
    { 0x000A7010u, "target_ref_set_at", sub_000A7010, hash_glue_target_ref_set_at, RET_INT, hash_writes_target_ref_set },
    { 0x000A74D0u, "nearest_target_offer", sub_000A74D0, hash_glue_nearest_target_offer, RET_VOID, hash_writes_nearest_target_offer },
    { 0x000A70E0u, "target_ref_copy", sub_000A70E0, hash_glue_target_ref_copy, RET_INT, hash_writes_target_ref_copy },
    { 0x000A7490u, "target_holder_ref", sub_000A7490, hash_glue_target_holder_ref, RET_INT, hash_writes_target_holder_ref },
    { 0x000A6F50u, "target_ref_is_live", sub_000A6F50, hash_glue_target_ref_is_live, RET_INT, hash_writes_none },
    { 0x001392C0u, "lua_pop_one", sub_001392C0, objects_glue_lua_pop_one, RET_INT, objects_writes_lua_pop_one },
    { 0x001392D0u, "lua_pop", sub_001392D0, objects_glue_lua_pop, RET_INT, objects_writes_lua_pop },
    { 0x00139430u, "lua_is_number", sub_00139430, objects_glue_lua_is_number, RET_INT, objects_writes_lua_is_number },
    { 0x000D6B80u, "rotation_matrix_to_quat", sub_000D6B80, matrix_glue_rotation_matrix_to_quat, RET_VOID, matrix_writes_rotation_matrix_to_quat },
    { 0x000D6B90u, "placement_copy", sub_000D6B90, memstr_glue_placement_copy, RET_INT, memstr_writes_placement_copy },
    { 0x000F86F0u, "gui_script_number", sub_000F86F0, objects_glue_gui_script_number, RET_ST0, objects_writes_gui_script_number },
    { 0x000F87A0u, "gui_script_vector", sub_000F87A0, objects_glue_gui_script_vector, RET_INT, objects_writes_gui_script_vector },
    { 0x000F8710u, "gui_number_or", sub_000F8710, widgets_glue_gui_number_or, RET_ST0, widgets_writes_gui_number_or },
    { 0x000F8750u, "gui_position", sub_000F8750, widgets_glue_gui_position, RET_VOID, widgets_writes_gui_position },
    { 0x000F8800u, "gui_colour", sub_000F8800, widgets_glue_gui_colour, RET_VOID, widgets_writes_gui_colour },
    { 0x000FC6D0u, "tween_ease", sub_000FC6D0, widgets_glue_tween_ease, RET_VOID, widgets_writes_tween_start },
    { 0x000FC7A0u, "tween_wave", sub_000FC7A0, widgets_glue_tween_wave, RET_VOID, widgets_writes_tween_start },
    { 0x000FE7C0u, "script_screen_size", sub_000FE7C0, widgets_glue_script_screen_size, RET_INT, widgets_writes_two_pushes },
    { 0x000FE810u, "script_screen_height", sub_000FE810, widgets_glue_script_screen_height, RET_INT, widgets_writes_one_push },
    { 0x000FE830u, "script_safe_area", sub_000FE830, widgets_glue_script_safe_area, RET_INT, widgets_writes_two_pushes },
    { 0x000FE860u, "script_safe_area_x", sub_000FE860, widgets_glue_script_safe_area_x, RET_INT, widgets_writes_one_push },
    { 0x00100110u, "picture_place_from_script", sub_00100110, objects_glue_picture_place_from_script, RET_VOID, objects_writes_picture_place_from_script },
    { 0x0006DCB0u, "holder_set_property", sub_0006DCB0, objects_glue_holder_set_property, RET_INT, objects_writes_holder_set_property },
    { 0x0006E110u, "number_chooser_set_property", sub_0006E110, objects_glue_number_chooser_set_property, RET_INT, objects_writes_number_chooser_set_property },
    { 0x00111540u, "variant_set_pick", sub_00111540, objects_glue_variant_set_pick, RET_INT, objects_writes_variant_set_pick },
    { 0x000D5410u, "format_into", sub_000D5410, memstr_glue_format_into, RET_INT, memstr_writes_format_into },
    { 0x000DB3C0u, "audio_folder_name", sub_000DB3C0, memstr_glue_audio_folder_name, RET_INT, memstr_writes_audio_folder_name },
    { 0x000D53D0u, "string_next_word", sub_000D53D0, memstr_glue_string_next_word, RET_INT, small_writes_decline },
    { 0x000D5EF0u, "quat_from_euler", sub_000D5EF0, vecmath_glue_quat_from_euler, RET_INT, vecmath_writes_quat_from_euler },
    { 0x00111870u, "facing_rotation", sub_00111870, vecmath_glue_facing_rotation, RET_VOID, vecmath_writes_facing_rotation },
    { 0x000D3D20u, "sound_slot_in_range", sub_000D3D20, vecmath_glue_sound_slot_in_range, RET_AL, vecmath_writes_none },
    { 0x0009D620u, "tilted_look_direction", sub_0009D620, vecmath_glue_tilted_look_direction, RET_INT, vecmath_writes_tilted_look_direction },
    { 0x00107D50u, "kind_has_entry", sub_00107D50, animation_glue_kind_has_entry, RET_AL, small_writes_none },
    { 0x0001A730u, "channel_root_speed", sub_0001A730, animation_glue_channel_root_speed, RET_VOID, animation_writes_channel_root_speed },
    { 0x0001A920u, "channel_world_speed", sub_0001A920, animation_glue_channel_world_speed, RET_VOID, animation_writes_channel_world_speed },
    { 0x0010F680u, "driven_track_set_position", sub_0010F680, animation_glue_driven_track_set_position, RET_INT, animation_writes_driven_track_set_position },
    { 0x0010F850u, "track_vector_step", sub_0010F850, animation_glue_track_vector_step, RET_VOID, animation_writes_decline },
    { 0x000221A0u, "live_target_ref", sub_000221A0, hash_glue_live_target_ref, RET_INT, hash_writes_none },
    { 0x001047C0u, "handle_place_object", sub_001047C0, objects_glue_handle_place_object, RET_INT, objects_writes_handle_place_object },
    { 0x000A9B10u, "watching_dozen_step", sub_000A9B10, objects_glue_watching_dozen_step, RET_VOID, objects_writes_decline },
    { 0x000A9780u, "watching_pair_step", sub_000A9780, objects_glue_watching_pair_step, RET_VOID, objects_writes_decline },
    { 0x00109820u, "object_life_tick", sub_00109820, objects_glue_object_life_tick, RET_VOID, objects_writes_object_life_tick },
    { 0x0010BFB0u, "attached_items_place", sub_0010BFB0, objects_glue_attached_items_place, RET_VOID, objects_writes_attached_items_place },
    { 0x0010BDB0u, "attached_effect_set_strength", sub_0010BDB0, objects_glue_attached_effect_set_strength, RET_VOID, objects_writes_attached_effect_set_strength },
    { 0x00108A80u, "placements_collect", sub_00108A80, objects_glue_placements_collect, RET_INT, objects_writes_placements_collect },
    { 0x0010C320u, "attached_lists_place", sub_0010C320, objects_glue_attached_lists_place, RET_VOID, objects_writes_attached_lists_place },
    { 0x000D03C0u, "object_pool_construct", sub_000D03C0, objects_glue_object_pool_construct, RET_INT, objects_writes_object_pool_construct },
    { 0x000D1910u, "pool_object_give_back", sub_000D1910, objects_glue_pool_object_give_back, RET_VOID, objects_writes_pool_object_give_back },
    { 0x000D1970u, "positioned_object_start", sub_000D1970, objects_glue_positioned_object_start, RET_INT, objects_writes_positioned_object_start },
    { 0x000D19D0u, "pool_object_spawn", sub_000D19D0, objects_glue_pool_object_spawn, RET_INT, objects_writes_pool_object_spawn },
    { 0x00067480u, "record64_erase", sub_00067480, arrays_glue_record64_erase, RET_INT, arrays_writes_record64_erase },
    { 0x000DBCE0u, "init_233bc4", sub_000DBCE0, objects_glue_init_233bc4, RET_INT, objects_writes_init_233bc4 },
    { 0x000DBEA0u, "delete_233bc4", sub_000DBEA0, objects_glue_delete_233bc4, RET_INT, objects_writes_delete_233bc4 },
    { 0x000E52C0u, "scale_2d_apply", sub_000E52C0, geometry_glue_scale_2d_apply, RET_INT, geometry_writes_scale_2d_apply },
    { 0x000FEFD0u, "record_use_register", sub_000FEFD0, records_glue_record_use_register, RET_INT, records_writes_record_use_register },
    { 0x00069480u, "vector56_open_gap", sub_00069480, arrays_glue_vector56_open_gap, RET_INT, arrays_writes_vector56_open_gap },
    { 0x0006DC70u, "vtable_22b894_set", sub_0006DC70, small_glue_vtable_22b894_set, RET_VOID, small_writes_ecx_4 },
    { 0x0003A3F0u, "vtable_clear", sub_0003A3F0, small_glue_vtable_clear, RET_INT, small_writes_ecx_4 },
    { 0x000D9BE0u, "global_250b0c_get", sub_000D9BE0, small_glue_global_250b0c_get, RET_INT, leaves_writes_none },
    { 0x00132030u, "global_286884_child", sub_00132030, small_glue_global_286884_child, RET_INT, leaves_writes_none },
    { 0x0010DCA0u, "vertex_sized_total", sub_0010DCA0, vertex_glue_vertex_sized_total, RET_INT, leaves_writes_none },
    { 0x0008A620u, "record72_find", sub_0008A620, arrays_glue_record72_find, RET_INT, arrays_writes_record72_find },
    { 0x0008AE20u, "owned_record_find", sub_0008AE20, arrays_glue_owned_record_find, RET_INT, arrays_writes_owned_record_find },
    { 0x00049BD0u, "array_erase_value", sub_00049BD0, arrays_glue_array_erase_value, RET_VOID, arrays_writes_array_erase_value },
    { 0x00089440u, "array4_erase_value", sub_00089440, arrays_glue_array4_erase_value, RET_VOID, arrays_writes_array4_erase_value },
    { 0x00091600u, "shift_records", sub_00091600, arrays_glue_shift_records, RET_INT, arrays_writes_shift_records },
    { 0x0005AE00u, "gap_shift_records", sub_0005AE00, arrays_glue_gap_shift_records, RET_INT, arrays_writes_gap_shift_records },
    { 0x00037EA0u, "search_record", sub_00037EA0, arrays_glue_search_record, RET_INT, arrays_writes_search_record },
    { 0x0008A730u, "shift_records_72", sub_0008A730, arrays_glue_shift_records_72, RET_INT, arrays_writes_shift_records_72 },
    { 0x0005FE50u, "find_slot", sub_0005FE50, arrays_glue_find_slot, RET_AL, arrays_writes_find_slot },
    { 0x0008A690u, "record12_erase", sub_0008A690, arrays_glue_record12_erase, RET_INT, arrays_writes_record12_erase },
    { 0x000D3D70u, "slot_object_setup", sub_000D3D70, objects_glue_slot_object_setup, RET_AL, objects_writes_slot_object_setup },
    { 0x000D3350u, "slot_play_at", sub_000D3350, objects_glue_slot_play_at, RET_VOID, objects_writes_slot_play_at },
    { 0x000D3F90u, "slot_hear", sub_000D3F90, objects_glue_slot_hear, RET_VOID, objects_writes_slot_hear },
    { 0x000D3930u, "sound_table_ensure", sub_000D3930, objects_glue_sound_table_ensure, RET_VOID, objects_writes_decline },
    { 0x000D3420u, "pending_sound_request", sub_000D3420, objects_glue_pending_sound_request, RET_VOID, objects_writes_decline },
    { 0x00037230u, "dword_clear_indirect", sub_00037230, small_glue_dword_clear_indirect, RET_VOID, small_writes_ecx_4 },
    { 0x0006ACF0u, "global_2487a8_flag_set", sub_0006ACF0, small_glue_global_2487a8_flag_set, RET_VOID, small_writes_global_2487a8_flag },
    { 0x0006AD00u, "global_2487a8_flag_clear", sub_0006AD00, small_glue_global_2487a8_flag_clear, RET_VOID, small_writes_global_2487a8_flag },
    { 0x001226E0u, "global_2867f4_bit1_set", sub_001226E0, small_glue_global_2867f4_bit1_set, RET_VOID, small_writes_global_2867f4 },
    { 0x001226F0u, "global_2867f4_bit1_clear", sub_001226F0, small_glue_global_2867f4_bit1_clear, RET_VOID, small_writes_global_2867f4 },
    { 0x001AA1C0u, "dword_copy_to_14", sub_001AA1C0, small_glue_dword_copy_to_14, RET_INT, leaves_writes_ecx_14_4 },
    { 0x001A9880u, "count_leading_sentinels", sub_001A9880, small_glue_count_leading_sentinels, RET_INT, leaves_writes_none },
    { 0x0007B9C0u, "flagged_tree_notify", sub_0007B9C0, objects_glue_flagged_tree_notify, RET_VOID, objects_writes_flagged_tree_notify },
    { 0x0004B350u, "placed_thing_play", sub_0004B350, objects_glue_placed_thing_play, RET_VOID, objects_writes_decline },
    { 0x0004B4F0u, "placed_thing_apply", sub_0004B4F0, objects_glue_placed_thing_apply, RET_VOID, objects_writes_decline },
    { 0x0004B660u, "placed_thing_show", sub_0004B660, objects_glue_placed_thing_show, RET_VOID, objects_writes_decline },
    { 0x0004C240u, "object_notify_inner", sub_0004C240, objects_glue_object_notify_inner, RET_INT, objects_writes_decline },
    { 0x0004DC70u, "object_as_kind_2b34a201", sub_0004DC70, objects_glue_object_as_kind_2b34a201, RET_INT, objects_writes_none },
    { 0x0004ED40u, "going_on_end", sub_0004ED40, objects_glue_going_on_end, RET_VOID, objects_writes_decline },
    { 0x00090070u, "camera_with_part_notify", sub_00090070, objects_glue_camera_with_part_notify, RET_VOID, objects_writes_decline },
    { 0x00090090u, "camera_with_part_stop", sub_00090090, objects_glue_camera_with_part_stop, RET_VOID, objects_writes_decline },
    { 0x0008C0B0u, "block_zero_init", sub_0008C0B0, objects_glue_block_zero_init, RET_VOID, objects_writes_block_zero_init },
    { 0x0008C120u, "saved_block_read", sub_0008C120, objects_glue_saved_block_read, RET_AL, objects_writes_saved_block_read },
    { 0x00082330u, "float_14_via_0c", sub_00082330, small_glue_float_14_via_0c, RET_ST0, small_writes_none },
    { 0x00051000u, "float_14_via_70", sub_00051000, small_glue_float_14_via_70, RET_ST0, small_writes_none },
    { 0x000CE670u, "refresh_2745b4", sub_000CE670, small_glue_refresh_2745b4, RET_INT, small_writes_2745b4 },
    { 0x000C79D0u, "forward_range_request", sub_000C79D0, objects_glue_forward_range_request, RET_INT, objects_writes_forward_range_request },
    { 0x0005D8F0u, "construct_vtables_22a7d4", sub_0005D8F0, objects_glue_construct_vtables_22a7d4, RET_INT, objects_writes_construct_vtables_22a7d4 },
    { 0x000D9400u, "register_object_d91f0", sub_000D9400, objects_glue_register_object_d91f0, RET_INT, objects_writes_register_object_d91f0 },
    { 0x000D3250u, "update_used_slots", sub_000D3250, objects_glue_update_used_slots, RET_VOID, objects_writes_update_used_slots },
    { 0x00069660u, "vector56_append", sub_00069660, arrays_glue_vector56_append, RET_INT, arrays_writes_vector56_append },
    { 0x00059E50u, "vector76_append", sub_00059E50, arrays_glue_vector76_append, RET_INT, arrays_writes_vector76_append },
    { 0x00059EB0u, "named_record_add", sub_00059EB0, arrays_glue_named_record_add, RET_AL, arrays_writes_named_record_add },
    { 0x0011D560u, "sorted_dword_insert", sub_0011D560, arrays_glue_sorted_dword_insert, RET_INT, arrays_writes_sorted_dword_insert },
    { 0x0010E720u, "dword_vector_insert", sub_0010E720, arrays_glue_dword_vector_insert, RET_INT, arrays_writes_dword_vector_insert },
    { 0x000CEEE0u, "scale_lookup", sub_000CEEE0, arrays_glue_scale_lookup, RET_ST0, arrays_writes_scale_lookup },
    { 0x00089980u, "retire_global_block", sub_00089980, small_glue_retire_global_block, RET_INT, small_writes_retire_global_block },
    { 0x0005FF10u, "refresh_selection", sub_0005FF10, objects_glue_refresh_selection, RET_INT, objects_writes_refresh_selection },
    { 0x0009E0D0u, "records_drop_between", sub_0009E0D0, arrays_glue_records_drop_between, RET_INT, arrays_writes_records_drop_between },
    { 0x0008AEF0u, "record72_insert", sub_0008AEF0, arrays_glue_record72_insert, RET_INT, arrays_writes_record72_insert },
    { 0x0008B2D0u, "second_table_store", sub_0008B2D0, arrays_glue_second_table_store, RET_AL, arrays_writes_second_table_store },
    { 0x0008B340u, "text_table_store", sub_0008B340, arrays_glue_text_table_store, RET_AL, arrays_writes_text_table_store },
    { 0x0008B090u, "text_table_remove", sub_0008B090, arrays_glue_text_table_remove, RET_VOID, arrays_writes_text_table_remove },
    { 0x0008B440u, "value_tables_destroy", sub_0008B440, arrays_glue_value_tables_destroy, RET_VOID, arrays_writes_value_tables_destroy },
    { 0x0008B530u, "value_tables_load", sub_0008B530, arrays_glue_value_tables_load, RET_VOID, arrays_writes_value_tables_load },
    { 0x001A72F0u, "vec3_minmax_accum", sub_001A72F0, geometry_glue_vec3_minmax_accum, RET_INT, geometry_writes_vec3_minmax },
    { 0x0010EF50u, "spherical_to_vec3", sub_0010EF50, vecmath_glue_spherical_to_vec3, RET_VOID, vecmath_writes_spherical_to_vec3 },
    { 0x0010EFB0u, "step_towards", sub_0010EFB0, vecmath_glue_step_towards, RET_ST0, vecmath_writes_none },
    { 0x00168690u, "vec4_replace_below", sub_00168690, vecmath_glue_vec4_replace_below, RET_INT, vecmath_writes_vec4_replace_below },
    { 0x001078C0u, "object_record_for_key", sub_001078C0, animation_glue_object_record_for_key, RET_INT, small_writes_none },
    { 0x00107A90u, "object_composed_matrix", sub_00107A90, matrix_glue_object_composed_matrix, RET_INT, matrix_writes_object_composed_matrix },
    { 0x0010ECE0u, "angle_turn_towards", sub_0010ECE0, vecmath_glue_angle_turn_towards, RET_ST0, vecmath_writes_angle_turn_between },
    { 0x0010EE10u, "angle_turn_between", sub_0010EE10, vecmath_glue_angle_turn_between, RET_ST0, vecmath_writes_angle_turn_between },
    { 0x000D55D0u, "quat_from_axis_angle", sub_000D55D0, vecmath_glue_quat_from_axis_angle, RET_VOID, vecmath_writes_quat_from_axis_angle },
    { 0x000D54E0u, "quat_between_directions", sub_000D54E0, vecmath_glue_quat_between_directions, RET_INT, vecmath_writes_quat_between_directions },
    { 0x000D7150u, "turn_from_z_axis", sub_000D7150, vecmath_glue_turn_from_z_axis, RET_VOID, vecmath_writes_turn_from_z_axis },
    { 0x000D6370u, "matrix_along_direction", sub_000D6370, vecmath_glue_matrix_along_direction, RET_INT, vecmath_writes_ecx_mat4 },
    { 0x000F2850u, "placed_node_update_world", sub_000F2850, matrix_glue_placed_node_update_world, RET_VOID, matrix_writes_placed_node_update_world },
    { 0x000CFC00u, "active_slot_claim", sub_000CFC00, objects_glue_active_slot_claim, RET_INT, objects_writes_active_slot_claim },
    { 0x000D02F0u, "delayed_sound_step", sub_000D02F0, objects_glue_delayed_sound_step, RET_VOID, objects_writes_delayed_sound_step },
    { 0x000D0250u, "delayed_sound_stop", sub_000D0250, objects_glue_delayed_sound_stop, RET_VOID, objects_writes_delayed_sound_stop },
    { 0x000D3AA0u, "delayed_request_update", sub_000D3AA0, objects_glue_delayed_request_update, RET_VOID, objects_writes_delayed_request_update },
    { 0x000D3B00u, "music_change", sub_000D3B00, objects_glue_music_change, RET_VOID, objects_writes_music_change },
    { 0x000D2280u, "slot_handover_update", sub_000D2280, objects_glue_slot_handover_update, RET_VOID, objects_writes_slot_handover_update },
    { 0x000D0A60u, "sounds_step", sub_000D0A60, objects_glue_sounds_step, RET_VOID, objects_writes_decline },
    { 0x000D0A40u, "all_sounds_stop", sub_000D0A40, objects_glue_all_sounds_stop, RET_VOID, objects_writes_all_sounds_stop },
    { 0x000D0A20u, "sounds_shut_down", sub_000D0A20, objects_glue_sounds_shut_down, RET_VOID, objects_writes_decline },
    { 0x000D0950u, "pool_manager_create", sub_000D0950, objects_glue_pool_manager_create, RET_VOID, objects_writes_decline },
    { 0x000D1BA0u, "pools_call_sounding", sub_000D1BA0, objects_glue_pools_call_sounding, RET_VOID, objects_writes_decline },
    { 0x000F55E0u, "holder_facing_plane", sub_000F55E0, matrix_glue_holder_facing_plane, RET_VOID, matrix_writes_holder_facing_plane },
    { 0x001A0090u, "facing_node_set_world", sub_001A0090, matrix_glue_facing_node_set_world, RET_INT, matrix_writes_facing_node_set_world },
    { 0x000E2970u, "linked_node_attach", sub_000E2970, objects_glue_linked_node_attach, RET_VOID, objects_writes_linked_node_attach },
    { 0x0005BC90u, "angle_tween_step", sub_0005BC90, geometry_glue_angle_tween_step, RET_INT, geometry_writes_angle_tween_step },
    { 0x0005BF00u, "angle_spring_step", sub_0005BF00, geometry_glue_angle_spring_step, RET_VOID, geometry_writes_angle_spring_step },
    { 0x0004E280u, "stick_to_square", sub_0004E280, geometry_glue_stick_to_square, RET_VOID, geometry_writes_stick_to_square },
    { 0x000CDB80u, "point_track_sample", sub_000CDB80, vecmath_glue_point_track_sample, RET_INT, vecmath_writes_point_track_sample },
    { 0x000CD440u, "vec3_track_speed", sub_000CD440, vecmath_glue_vec3_track_speed, RET_VOID, vecmath_writes_vec3_track_speed },
    { 0x0010F100u, "look_tracks_sample", sub_0010F100, vecmath_glue_look_tracks_sample, RET_VOID, vecmath_writes_look_tracks_sample },
    { 0x0010F240u, "look_tracks_reset", sub_0010F240, vecmath_glue_look_tracks_reset, RET_INT, vecmath_writes_look_tracks_reset },
    { 0x0010F6D0u, "look_tracks_step", sub_0010F6D0, vecmath_glue_look_tracks_step, RET_VOID, vecmath_writes_look_tracks_step },
    { 0x0010F880u, "look_sets_sample", sub_0010F880, vecmath_glue_look_sets_sample, RET_VOID, vecmath_writes_look_sets_sample },
    { 0x001147E0u, "track_player_advance", sub_001147E0, vecmath_glue_track_player_advance, RET_AL, vecmath_writes_track_player_advance },
    { 0x00114770u, "track_player_start", sub_00114770, vecmath_glue_track_player_start, RET_INT, vecmath_writes_track_player_start },
    { 0x0010C6D0u, "track_player_list_start", sub_0010C6D0, vecmath_glue_track_player_list_start, RET_INT, vecmath_writes_track_player_list_start },
    { 0x0017BD70u, "sincos_table_fill", sub_0017BD70, vecmath_glue_sincos_table_fill, RET_INT, vecmath_writes_sincos_table_fill },
    { 0x00092B20u, "orient_ring3_update", sub_00092B20, vecmath_glue_orient_ring3_update, RET_INT, vecmath_writes_orient_ring3_update },
    { 0x00034140u, "orient_tween_update", sub_00034140, geometry_glue_orient_tween_update, RET_VOID, geometry_writes_orient_tween_update },
    { 0x0003B270u, "swing_parts_update", sub_0003B270, geometry_glue_swing_parts_update, RET_VOID, geometry_writes_swing_parts_update },
    { 0x0003B5D0u, "swinger_step", sub_0003B5D0, geometry_glue_swinger_step, RET_VOID, geometry_writes_decline },
    { 0x0003AD20u, "swinger_construct", sub_0003AD20, geometry_glue_swinger_construct, RET_INT, geometry_writes_decline },
    { 0x0003BD00u, "swinger_note_bones", sub_0003BD00, geometry_glue_swinger_note_bones, RET_VOID, geometry_writes_decline },
    { 0x00034660u, "turning_object_update", sub_00034660, geometry_glue_turning_object_update, RET_VOID, geometry_writes_turning_object_update },
    { 0x0008DC30u, "vector2_rotate", sub_0008DC30, geometry_glue_vector2_rotate, RET_VOID, geometry_writes_vector2_rotate },
    { 0x0011DFD0u, "zero_fill_30", sub_0011DFD0, small_glue_zero_fill_30, RET_INT, small_writes_zero_fill_30 },
    { 0x000B83C0u, "clear_return_self", sub_000B83C0, small_glue_clear_return_self, RET_INT, small_writes_clear_return_self },
    { 0x00163C70u, "headed_array_construct", sub_00163C70, small_glue_headed_array_construct, RET_INT, small_writes_headed_array_construct },
    { 0x000CFCD0u, "claim_object", sub_000CFCD0, small_glue_claim_object, RET_INT, small_writes_claim_object },
    { 0x00093BF0u, "node_list_erase_self", sub_00093BF0, containers_glue_node_list_erase_self, RET_INT, containers_writes_node_list_erase_self },
    { 0x000CF0B0u, "curve_sample_next", sub_000CF0B0, anim_glue_curve_sample_next, RET_INT, anim_writes_curve_sample_next },
    { 0x000CF0F0u, "blend_curve_make", sub_000CF0F0, anim_glue_blend_curve_make, RET_VOID, anim_writes_blend_curve_make },
    { 0x0009BF40u, "forward_flag", sub_0009BF40, objects_glue_forward_flag, RET_INT, objects_writes_forward_flag },
    { 0x000D1C80u, "flag_objects", sub_000D1C80, objects_glue_flag_objects, RET_VOID, objects_writes_flag_objects },
    { 0x000D1C10u, "pools_mark_kinds", sub_000D1C10, objects_glue_pools_mark_kinds, RET_VOID, objects_writes_pools_mark_kinds },
    { 0x00113EE0u, "reset_init_block", sub_00113EE0, small_glue_reset_init_block, RET_INT, small_writes_reset_init_block },
    { 0x000C6EB0u, "construct_params", sub_000C6EB0, small_glue_construct_params, RET_INT, small_writes_construct_params },
    { 0x000FF280u, "construct_record_248", sub_000FF280, records_glue_construct_record_248, RET_INT, records_writes_construct_record_248 },
    { 0x000FF390u, "construct_record_248_set", sub_000FF390, records_glue_construct_record_248_set, RET_INT, records_writes_construct_record_248_set },
    { 0x000FEF30u, "retire_record_node", sub_000FEF30, records_glue_retire_record_node, RET_VOID, records_writes_retire_record_node },
    { 0x0011D650u, "pool_take_clear", sub_0011D650, lists_glue_pool_take_clear, RET_INT, lists_writes_pool_take_clear },
    { 0x00110820u, "ordered_tree_remove", sub_00110820, lists_glue_ordered_tree_remove, RET_VOID, lists_writes_ordered_tree_remove },
    { 0x00113B10u, "used_pool_construct", sub_00113B10, lists_glue_used_pool_construct, RET_INT, lists_writes_used_pool_construct },
    { 0x00113DA0u, "used_pool_take", sub_00113DA0, lists_glue_used_pool_take, RET_INT, lists_writes_used_pool_take },
    { 0x00113AE0u, "used_pool_subject_entry", sub_00113AE0, lists_glue_used_pool_subject_entry, RET_INT, lists_writes_used_pool_subject_entry },
    { 0x001320B0u, "vec4_send_zero", sub_001320B0, leaves_glue_vec4_send_zero, RET_INT, leaves_writes_vec4_send_zero },
    { 0x0006F620u, "noop_clear60", sub_0006F620, small_glue_noop_clear60, RET_INT, small_writes_noop_clear60 },
    { 0x00048F10u, "construct_tuned", sub_00048F10, small_glue_construct_tuned, RET_INT, small_writes_construct_tuned },
    { 0x001AF060u, "stamp_globals", sub_001AF060, small_glue_stamp_globals, RET_INT, small_writes_stamp_globals },
    { 0x000AA6C0u, "construct_sentinel", sub_000AA6C0, classes_glue_construct_sentinel, RET_INT, classes_writes_construct_sentinel },
    { 0x00114750u, "record_114750_init", sub_00114750, classes_glue_record_114750_init, RET_INT, classes_writes_record_114750_init },
    { 0x000AA720u, "construct_22af08", sub_000AA720, classes_glue_construct_22af08, RET_INT, classes_writes_construct_sentinel },
    { 0x0001D3D0u, "construct_227218", sub_0001D3D0, classes_glue_construct_227218, RET_INT, classes_writes_construct_227218 },
    { 0x00026800u, "construct_227b4c", sub_00026800, classes_glue_construct_227b4c, RET_INT, classes_writes_construct_227b4c },
    { 0x00128C80u, "quat_self_from_matrix", sub_00128C80, matrix_glue_quat_self_from_matrix, RET_INT, matrix_writes_quat_self_from_matrix },
    { 0x000D6110u, "matrix_inverse_affine", sub_000D6110, matrix_glue_inverse_affine, RET_VOID, matrix_writes_inverse_affine },
    { 0x000945D0u, "vector_erase_shift_tail", sub_000945D0, arrays_glue_vector_erase_shift_tail, RET_INT, arrays_writes_vector_erase_shift_tail },
    { 0x0010F270u, "array48_erase", sub_0010F270, arrays_glue_array48_erase, RET_VOID, arrays_writes_array48_erase },
    { 0x0010C340u, "array28_make_room", sub_0010C340, arrays_glue_array28_make_room, RET_VOID, arrays_writes_array28_make_room },
    { 0x000E47D0u, "owned_vector_erase", sub_000E47D0, arrays_glue_owned_vector_erase, RET_VOID, lod_writes_decline },
    { 0x000E4850u, "doomed_destroy", sub_000E4850, arrays_glue_doomed_destroy, RET_VOID, lod_writes_decline },
    { 0x000E4900u, "doomed_free_all", sub_000E4900, arrays_glue_doomed_free_all, RET_VOID, lod_writes_decline },
    { 0x000E32B0u, "picture_done", sub_000E32B0, arrays_glue_picture_done, RET_VOID, lod_writes_decline },
    { 0x0016B3F0u, "ray_tri_signs", sub_0016B3F0, matrix_glue_ray_tri_signs, RET_INT, matrix_writes_ray_tri_signs },
    { 0x0017E540u, "butterfly32_inplace", sub_0017E540, matrix_glue_butterfly32_inplace, RET_VOID, matrix_writes_butterfly32_inplace },
    { 0x000F2420u, "hierarchy_update_ring", sub_000F2420, matrix_glue_hierarchy_update_ring, RET_INT, matrix_writes_hierarchy_update_ring },
    { 0x00125040u, "attachment_vec3", sub_00125040, objects_glue_attachment_vec3, RET_INT, objects_writes_attachment_vec3 },
    { 0x00167810u, "line_pair_closest", sub_00167810, matrix_glue_line_pair_closest, RET_INT, matrix_writes_line_pair_closest },
    { 0x001A5E50u, "const_8", sub_001A5E50, small_glue_const_8, RET_INT, small_writes_none },
    { 0x00184940u, "const_9", sub_00184940, small_glue_const_9, RET_INT, small_writes_none },
    { 0x00185910u, "const_10", sub_00185910, small_glue_const_10, RET_INT, small_writes_none },
    { 0x00184460u, "const_12", sub_00184460, small_glue_const_12, RET_INT, small_writes_none },
    { 0x00163630u, "const_17", sub_00163630, small_glue_const_17, RET_INT, small_writes_none },
    { 0x000C00C0u, "const_address_270b14", sub_000C00C0, small_glue_const_address_270b14, RET_INT, small_writes_none },
    { 0x0017BC20u, "global_2871f8", sub_0017BC20, small_glue_global_2871f8, RET_INT, small_writes_none },
    { 0x00164CB0u, "dword_10", sub_00164CB0, small_glue_dword_10, RET_INT, small_writes_none },
    { 0x001AA330u, "addr_90", sub_001AA330, small_glue_addr_90, RET_INT, small_writes_none },
    { 0x00011F30u, "child_10_plus_38", sub_00011F30, small_glue_child_10_plus_38, RET_INT, small_writes_none },
    { 0x00043440u, "flags_235c84_10101", sub_00043440, small_glue_flags_235c84_10101, RET_INT, small_writes_none },
    { 0x0007F3D0u, "flags_235c80_10040b00", sub_0007F3D0, small_glue_flags_235c80_10040b00, RET_INT, small_writes_none },
    { 0x00087F70u, "flags_235c80_20040100", sub_00087F70, small_glue_flags_235c80_20040100, RET_INT, small_writes_none },
    { 0x0006B810u, "owner_field_bf8", sub_0006B810, small_glue_owner_field_bf8, RET_INT, small_writes_none },
    { 0x0007E2A0u, "set_field_338", sub_0007E2A0, small_glue_set_field_338, RET_INT, small_writes_set_field_338 },
    { 0x00093C10u, "tracked_object_init", sub_00093C10, lists_glue_tracked_object_init, RET_INT, lists_writes_tracked_object_init },
    { 0x00093B30u, "tracked_objects_draw", sub_00093B30, lists_glue_tracked_objects_draw, RET_VOID, lists_writes_decline },
    { 0x000B9840u, "probe_table_remove_shifted", sub_000B9840, hash_glue_probe_table_remove_shifted, RET_INT, hash_writes_probe_table_remove_shifted },
    { 0x000B9900u, "probe_table_erase_key", sub_000B9900, hash_glue_probe_table_erase_key, RET_INT, hash_writes_probe_table_erase_key },
    { 0x001A9A60u, "probe_table_remove_masked", sub_001A9A60, hash_glue_probe_table_remove_masked, RET_INT, hash_writes_probe_table_remove_masked },
    { 0x001A9B30u, "string_table_remove", sub_001A9B30, string_table_glue_remove, RET_INT, string_table_writes_remove },
    { 0x000740B0u, "four_word_message_init", sub_000740B0, small_glue_four_word_message_init, RET_INT, small_writes_four_word_message },
    { 0x000A12C0u, "owner_first_dword", sub_000A12C0, small_glue_owner_first_dword, RET_INT, small_writes_none },
    { 0x000E9080u, "use_counted_bump", sub_000E9080, small_glue_use_counted_bump, RET_INT, small_writes_use_counted_bump },
    { 0x0012B5F0u, "set_byte_b1", sub_0012B5F0, small_glue_set_byte_b1, RET_INT, small_writes_set_byte_b1 },
    { 0x0001AF50u, "flags_any_1", sub_0001AF50, small_glue_flags_any_1, RET_INT, small_writes_none },
    { 0x000214A0u, "flags_any_f", sub_000214A0, small_glue_flags_any_f, RET_INT, small_writes_none },
    { 0x001A18E0u, "clear_words_1c", sub_001A18E0, small_glue_clear_words_1c, RET_INT, small_writes_clear_words_1c },
    { 0x001AA300u, "four_dword_init", sub_001AA300, small_glue_four_dword_init, RET_INT, small_writes_four_dword_init },
    { 0x0012AED0u, "child_value_08_set", sub_0012AED0, small_glue_child_value_08_set, RET_INT, small_writes_none },
    { 0x001A5E80u, "source_words_copy", sub_001A5E80, small_glue_source_words_copy, RET_INT, small_writes_source_words_copy },
    { 0x00070670u, "clock_copy_on_message", sub_00070670, small_glue_clock_copy_on_message, RET_INT, small_writes_clock_copy_on_message },
    { 0x001360B0u, "objects_interact_24_1c", sub_001360B0, small_glue_objects_interact_24_1c, RET_INT, small_writes_arg0_byte },
    { 0x0009C120u, "switchable_set_enabled", sub_0009C120, small_glue_switchable_set_enabled, RET_INT, small_writes_switchable_set_enabled },
    { 0x000C3990u, "sample_record_fold", sub_000C3990, small_glue_sample_record_fold, RET_INT, small_writes_sample_record_fold },
    { 0x000E4E50u, "scaled_forward_axis", sub_000E4E50, small_glue_scaled_forward_axis, RET_INT, small_writes_scaled_forward_axis },
    { 0x0012B470u, "anchor_cache_get", sub_0012B470, small_glue_anchor_cache_get, RET_INT, small_writes_anchor_cache_get },
    { 0x0012BB30u, "anchor_cache_set", sub_0012BB30, small_glue_anchor_cache_set, RET_INT, small_writes_anchor_cache_set },
    { 0x00123B90u, "offset_placer_update", sub_00123B90, small_glue_offset_placer_update, RET_INT, small_writes_offset_placer_update },
    { 0x0012FEC0u, "any_object_flagged", sub_0012FEC0, small_glue_any_object_flagged, RET_INT, small_writes_none },
    { 0x00124FA0u, "tracked_point", sub_00124FA0, small_glue_tracked_point, RET_INT, small_writes_tracked_point },
    { 0x000DB750u, "slot_record_address", sub_000DB750, small_glue_slot_record_address, RET_INT, small_writes_slot_record },
    { 0x000DB7F0u, "slot_record_fill", sub_000DB7F0, small_glue_slot_record_fill, RET_INT, small_writes_slot_record_fill },
    { 0x000D2DB0u, "stepped_meter_advance", sub_000D2DB0, small_glue_stepped_meter_advance, RET_INT, small_writes_stepped_meter_advance },
    { 0x00163A20u, "sphere_set_bounds", sub_00163A20, small_glue_sphere_set_bounds, RET_INT, small_writes_sphere_set_bounds },
    { 0x000E2910u, "tree_find_by_key", sub_000E2910, objects_glue_tree_find_by_key, RET_INT, small_writes_none },
    { 0x000E50F0u, "tree_find_or_root", sub_000E50F0, objects_glue_tree_find_or_root, RET_INT, small_writes_none },
    { 0x0003BF90u, "construct_counted_object", sub_0003BF90, objects_glue_construct_counted_object, RET_INT, objects_writes_construct_counted_object },
    { 0x0008AF50u, "sorted_pair_table_erase", sub_0008AF50, containers_glue_sorted_pair_table_erase, RET_INT, containers_writes_sorted_pair_table_erase },
    { 0x00059C40u, "erase_range_76", sub_00059C40, arrays_glue_erase_range_76, RET_INT, arrays_writes_erase_range_76 },
    { 0x0005A240u, "vector76_destroy", sub_0005A240, arrays_glue_vector76_destroy, RET_VOID, arrays_writes_vector76_destroy },
    { 0x0005CA70u, "erase_range_28", sub_0005CA70, arrays_glue_erase_range_28, RET_VOID, arrays_writes_erase_range_28 },
    { 0x0005C7A0u, "object_vector_destroy", sub_0005C7A0, arrays_glue_object_vector_destroy, RET_VOID, objects_writes_decline },
    { 0x0005C620u, "timed_objects_step", sub_0005C620, arrays_glue_timed_objects_step, RET_VOID, objects_writes_decline },
    { 0x0005D390u, "vector28_kept_destroy", sub_0005D390, arrays_glue_vector28_kept_destroy, RET_VOID, arrays_writes_vector28_kept_destroy },
    { 0x00059B40u, "insert_range_76", sub_00059B40, arrays_glue_insert_range_76, RET_INT, arrays_writes_insert_range_76 },
    { 0x0010E370u, "find_sorted", sub_0010E370, arrays_glue_find_sorted, RET_INT, arrays_writes_find_sorted },
    { 0x0010E520u, "grow_arena", sub_0010E520, arrays_glue_grow_arena, RET_INT, arrays_writes_grow_arena },
    { 0x000CE570u, "construct_record_table", sub_000CE570, objects_glue_construct_record_table, RET_INT, objects_writes_construct_record_table },
    { 0x00134650u, "construct_system_object", sub_00134650, objects_glue_construct_system_object, RET_INT, objects_writes_construct_system_object },
    { 0x000DB2D0u, "construct_manager", sub_000DB2D0, objects_glue_construct_manager, RET_INT, objects_writes_construct_manager },
    { 0x00097950u, "construct_tuning_block", sub_00097950, objects_glue_construct_tuning_block, RET_INT, objects_writes_construct_tuning_block },
    { 0x000D1E30u, "construct_controller", sub_000D1E30, objects_glue_construct_controller, RET_INT, objects_writes_construct_controller },
    { 0x000677B0u, "construct_physics_descriptor", sub_000677B0, objects_glue_construct_physics_descriptor, RET_INT, objects_writes_construct_physics_descriptor },
    { 0x0007B900u, "matrix_gather_rows", sub_0007B900, geometry_glue_matrix_gather_rows, RET_INT, geometry_writes_matrix_gather_rows },
    { 0x000B4B08u, "list_record_update", sub_000B4B08, lists_glue_list_record_update, RET_VOID, lists_writes_list_record_update },
    { 0x000B4863u, "system_heap_join", sub_000B4863, memory_glue_system_heap_join, RET_INT, memory_writes_system_heap_join },
    { 0x0004B610u, "mark_subtree_flag20", sub_0004B610, lists_glue_mark_subtree_flag20, RET_INT, lists_writes_mark_subtree_flag20 },
    { 0x000D9F50u, "construct_233980", sub_000D9F50, classes_glue_construct_233980, RET_INT, classes_writes_construct_233980 },
    { 0x000DEC80u, "named_list_object_construct", sub_000DEC80, classes_glue_named_list_object_construct, RET_INT, classes_writes_named_list_object_construct },
    { 0x000D9510u, "construct_named_object", sub_000D9510, classes_glue_construct_named_object, RET_INT, classes_writes_construct_named_object },
    { 0x000D7FD0u, "memory_object_construct", sub_000D7FD0, classes_glue_memory_object_construct, RET_INT, classes_writes_memory_object_construct },
    { 0x000D82B0u, "clock_object_construct", sub_000D82B0, classes_glue_clock_object_construct, RET_VOID, classes_writes_decline },
    { 0x000DAE10u, "debug_drivers_construct", sub_000DAE10, classes_glue_debug_drivers_construct, RET_VOID, classes_writes_debug_drivers_construct },
    { 0x000D9A30u, "construct_callstack_object", sub_000D9A30, classes_glue_construct_callstack_object, RET_INT, classes_writes_construct_callstack_object },
    { 0x000D9630u, "debug_symbol_construct", sub_000D9630, classes_glue_debug_symbol_construct, RET_VOID, small_writes_decline },
    { 0x000DAA90u, "driver_construct", sub_000DAA90, classes_glue_driver_construct, RET_INT, classes_writes_driver_construct },
    { 0x000D7540u, "error_object_construct", sub_000D7540, classes_glue_error_object_construct, RET_INT, classes_writes_error_object_construct },
    { 0x000DA9A0u, "copy_colon_or_prefixed", sub_000DA9A0, memstr_glue_copy_colon_or_prefixed, RET_INT, memstr_writes_copy_colon_or_prefixed },
    { 0x000B0B50u, "construct_vec3_pair", sub_000B0B50, classes_glue_construct_vec3_pair, RET_INT, classes_writes_construct_vec3_pair },
    { 0x000AD3F0u, "construct_230490", sub_000AD3F0, classes_glue_construct_230490, RET_INT, classes_writes_construct_230490 },
    { 0x000AB610u, "construct_2303cc", sub_000AB610, classes_glue_construct_2303cc, RET_INT, classes_writes_construct_2303cc },
    { 0x000AB2E0u, "construct_230340", sub_000AB2E0, classes_glue_construct_230340, RET_INT, classes_writes_construct_sentinel },
    { 0x0010E790u, "map_insert_if_absent", sub_0010E790, arrays_glue_map_insert_if_absent, RET_INT, arrays_writes_map_insert_if_absent },
    { 0x000954D0u, "find_resource_c1927c00", sub_000954D0, resources_glue_find_c1927c00, RET_INT, resources_writes_none },
    { 0x00097B00u, "tuning_resource_find", sub_00097B00, resources_glue_tuning_resource_find, RET_INT, resources_writes_none },
    { 0x000975A0u, "resource_holder_construct", sub_000975A0, resources_glue_resource_holder_construct, RET_INT, resources_writes_resource_holder_construct },
    { 0x000970C0u, "named_lists_reset", sub_000970C0, resources_glue_named_lists_reset, RET_VOID, resources_writes_named_lists_reset },
    { 0x000AE990u, "paper_material_drop", sub_000AE990, resources_glue_paper_material_drop, RET_VOID, resources_writes_decline },
    { 0x000AE980u, "paper_material_get", sub_000AE980, resources_glue_paper_material_get, RET_VOID, resources_writes_decline },
    { 0x000ADF60u, "leaf_material_drop", sub_000ADF60, resources_glue_leaf_material_drop, RET_VOID, resources_writes_decline },
    { 0x000ADF50u, "leaf_material_get", sub_000ADF50, resources_glue_leaf_material_get, RET_VOID, resources_writes_decline },
    { 0x000AD3D0u, "flower_material_drop", sub_000AD3D0, resources_glue_flower_material_drop, RET_VOID, resources_writes_decline },
    { 0x000AD3C0u, "flower_material_get", sub_000AD3C0, resources_glue_flower_material_get, RET_VOID, resources_writes_decline },
    { 0x000ABE80u, "dust_material_drop", sub_000ABE80, resources_glue_dust_material_drop, RET_VOID, resources_writes_decline },
    { 0x000ABE70u, "dust_material_get", sub_000ABE70, resources_glue_dust_material_get, RET_VOID, resources_writes_decline },
    { 0x000AB5F0u, "butterfly_material_drop", sub_000AB5F0, resources_glue_butterfly_material_drop, RET_VOID, resources_writes_decline },
    { 0x000AB5E0u, "butterfly_material_get", sub_000AB5E0, resources_glue_butterfly_material_get, RET_VOID, resources_writes_decline },
    { 0x000D1870u, "find_resource_1520e7af", sub_000D1870, resources_glue_find_1520e7af, RET_INT, resources_writes_none },
    { 0x00110570u, "id_table_lookup", sub_00110570, resources_glue_id_table_lookup, RET_INT, resources_writes_none },
    { 0x000679C0u, "spawner_types_any_counted", sub_000679C0, resources_glue_spawner_types_any_counted, RET_INT, resources_writes_none },
    { 0x001105F0u, "find_resource_of_four_types", sub_001105F0, resources_glue_find_resource_of_four_types, RET_INT, resources_writes_none },
    { 0x00069590u, "spawner_due", sub_00069590, resources_glue_spawner_due, RET_INT, resources_writes_spawner_due },
    { 0x00069810u, "spawn_request_read", sub_00069810, resources_glue_spawn_request_read, RET_AL, resources_writes_decline },
    { 0x000AF860u, "numbered_resource_next", sub_000AF860, resources_glue_numbered_resource_next, RET_INT, resources_writes_numbered_resource_next },
    { 0x000DE840u, "resource_touch", sub_000DE840, resources_glue_touch, RET_INT, resources_writes_decline },
    { 0x000DE580u, "cache_blocks_unpack", sub_000DE580, resources_glue_cache_blocks_unpack, RET_AL, resources_writes_decline },
    { 0x000DE040u, "cache_make_room", sub_000DE040, resources_glue_cache_make_room, RET_AL, resources_writes_decline },
    { 0x000DDE30u, "resource_cache_construct", sub_000DDE30, resources_glue_cache_construct, RET_INT, resources_writes_cache_construct },
    { 0x000DDD00u, "cache_block_drop", sub_000DDD00, resources_glue_cache_block_drop, RET_AL, resources_writes_decline },
    { 0x000DB1A0u, "resource_data_for", sub_000DB1A0, resources_glue_data_for, RET_INT, resources_writes_decline },
    { 0x000DCDE0u, "file_read_ended", sub_000DCDE0, resources_glue_file_read_ended, RET_VOID, resources_writes_decline },
    { 0x000DCC10u, "resource_file_step", sub_000DCC10, resources_glue_file_step, RET_VOID, resources_writes_decline },
    { 0x000DBF40u, "resource_file_open", sub_000DBF40, resources_glue_file_open, RET_INT, resources_writes_decline },
    { 0x000DBEE0u, "resource_file_close", sub_000DBEE0, resources_glue_file_close, RET_VOID, resources_writes_decline },
    { 0x000DE1E0u, "cache_read_block", sub_000DE1E0, resources_glue_cache_read_block, RET_AL, resources_writes_decline },
    { 0x000DDFC0u, "cache_throw_out_all", sub_000DDFC0, resources_glue_cache_throw_out_all, RET_VOID, resources_writes_decline },
    { 0x0019FDD0u, "resource_touch_current", sub_0019FDD0, resources_glue_touch_current, RET_VOID, resources_writes_touch_current },
    { 0x000B9CB0u, "shared_string_free", sub_000B9CB0, memory_glue_shared_string_free, RET_INT, memory_writes_shared_string_free },
    { 0x000B9CD0u, "shared_string_new", sub_000B9CD0, memory_glue_shared_string_new, RET_INT, memory_writes_shared_string_new },
    { 0x000B9C70u, "string_duplicate", sub_000B9C70, memory_glue_string_duplicate, RET_INT, memory_writes_string_duplicate },
    { 0x000BCA80u, "scratch_array_construct", sub_000BCA80, memory_glue_scratch_array_construct, RET_INT, memory_writes_scratch_array_construct },
    { 0x000BCCE0u, "scratch16_array_construct", sub_000BCCE0, memory_glue_scratch16_array_construct, RET_INT, memory_writes_scratch16_array_construct },
    { 0x000BCBB0u, "scratch4_second_array_construct", sub_000BCBB0, memory_glue_scratch4_second_array_construct, RET_INT, memory_writes_scratch4_array_construct },
    { 0x000BA9E0u, "scratch4_array_construct", sub_000BA9E0, memory_glue_scratch4_array_construct, RET_INT, memory_writes_scratch4_array_construct },
    { 0x000BCB10u, "scratch_array_destroy", sub_000BCB10, memory_glue_scratch_array_destroy, RET_VOID, memory_writes_scratch_array_destroy },
    { 0x000BCD70u, "scratch16_array_destroy", sub_000BCD70, memory_glue_scratch16_array_destroy, RET_VOID, memory_writes_scratch16_array_destroy },
    { 0x000BCC40u, "scratch4_second_array_destroy", sub_000BCC40, memory_glue_scratch4_second_array_destroy, RET_VOID, memory_writes_scratch4_array_destroy },
    { 0x000BAA70u, "scratch4_array_destroy", sub_000BAA70, memory_glue_scratch4_array_destroy, RET_VOID, memory_writes_scratch4_array_destroy },
    { 0x000C49E0u, "scratch48_array_construct", sub_000C49E0, memory_glue_scratch48_array_construct, RET_INT, memory_writes_scratch48_array_construct },
    { 0x000C4A80u, "scratch48_array_destroy", sub_000C4A80, memory_glue_scratch48_array_destroy, RET_VOID, memory_writes_scratch48_array_destroy },
    { 0x001298F0u, "hit_collector_destroy", sub_001298F0, memory_glue_hit_collector_destroy, RET_VOID, memory_writes_hit_collector_destroy },
    { 0x000BCE10u, "collector_take_pair", sub_000BCE10, memory_glue_collector_take_pair, RET_VOID, memory_writes_collector_take_pair },
    { 0x000BCFC0u, "pair_collector_destroy", sub_000BCFC0, memory_glue_pair_collector_destroy, RET_VOID, memory_writes_pair_collector_destroy },
    { 0x0010D950u, "vertex_data_release", sub_0010D950, memory_glue_vertex_data_release, RET_INT, memory_writes_vertex_data_release },
    { 0x000668C0u, "vertex_nodes_erase", sub_000668C0, memory_glue_vertex_nodes_erase, RET_INT, memory_writes_vertex_nodes_erase },
    { 0x00186FE0u, "named_object_destroy", sub_00186FE0, memory_glue_named_object_destroy, RET_VOID, memory_writes_named_object_destroy },
    { 0x00181500u, "manager_release", sub_00181500, memory_glue_manager_release, RET_INT, memory_writes_manager_release },
    { 0x00181540u, "manager_release_sized", sub_00181540, memory_glue_manager_release_sized, RET_INT, memory_writes_manager_release },
    { 0x000B8D00u, "memory_manager_set", sub_000B8D00, memory_glue_memory_manager_set, RET_VOID, memory_writes_memory_manager_set },
    { 0x0004EC10u, "vertex_base_delete", sub_0004EC10, memory_glue_vertex_base_delete, RET_INT, memory_writes_vertex_base_delete },
    { 0x0004ED20u, "vertex_object_destroy", sub_0004ED20, memory_glue_vertex_object_destroy, RET_INT, memory_writes_vertex_object_destroy },
    { 0x000AB340u, "vertex_object_second_delete", sub_000AB340, memory_glue_vertex_object_second_delete, RET_INT, memory_writes_vertex_object_delete },
    { 0x000666E0u, "vertex_object_delete", sub_000666E0, memory_glue_vertex_object_delete, RET_INT, memory_writes_vertex_object_delete },
    { 0x000F2990u, "block_pair_free", sub_000F2990, memory_glue_block_pair_free, RET_INT, memory_writes_block_pair_free },
    { 0x00095C60u, "owned_blocks_erase", sub_00095C60, memory_glue_owned_blocks_erase, RET_VOID, memory_writes_owned_blocks_erase },
    { 0x00097730u, "strike_pairs_step", sub_00097730, memory_glue_strike_pairs_step, RET_VOID, memory_writes_decline },
    { 0x00096700u, "event_listener_remove", sub_00096700, memory_glue_event_listener_remove, RET_VOID, memory_writes_decline },
    { 0x000956B0u, "listener_queue_of", sub_000956B0, memory_glue_listener_queue_of, RET_INT, hash_writes_none },
    { 0x00096570u, "listener_queues_delete", sub_00096570, memory_glue_listener_queues_delete, RET_VOID, memory_writes_decline },
    { 0x00096330u, "event_queue_set_closed", sub_00096330, memory_glue_event_queue_set_closed, RET_VOID, memory_writes_decline },
    { 0x000962D0u, "event_queue_for_listeners", sub_000962D0, memory_glue_event_queue_for_listeners, RET_VOID, memory_writes_decline },
    { 0x00096200u, "event_queues_deliver", sub_00096200, memory_glue_event_queues_deliver, RET_VOID, memory_writes_decline },
    { 0x000961A0u, "event_listener_add", sub_000961A0, memory_glue_event_listener_add, RET_VOID, memory_writes_decline },
    { 0x00097800u, "owned_blocks_destroy", sub_00097800, memory_glue_owned_blocks_destroy, RET_VOID, memory_writes_owned_blocks_destroy },
    { 0x000E6B90u, "resource_parts_unload", sub_000E6B90, memory_glue_resource_parts_unload, RET_VOID, memory_writes_resource_parts_unload },
    { 0x000E6E10u, "resource_parts_unload_base", sub_000E6E10, memory_glue_resource_parts_unload_base, RET_VOID, memory_writes_resource_parts_unload_base },
    { 0x000E6D90u, "resource_unload", sub_000E6D90, memory_glue_resource_unload, RET_VOID, memory_writes_resource_unload },
    { 0x0006FCB0u, "class_22b894_delete", sub_0006FCB0, memory_glue_class_22b894_delete, RET_INT, memory_writes_vtable_only_delete },
    { 0x000591C0u, "class_229fb4_delete", sub_000591C0, memory_glue_class_229fb4_delete, RET_INT, memory_writes_decline },
    { 0x0006B060u, "class_22b360_delete", sub_0006B060, memory_glue_class_22b360_delete, RET_INT, memory_writes_decline },
    { 0x00066D90u, "class_22af4c_delete", sub_00066D90, memory_glue_class_22af4c_delete, RET_INT, memory_writes_decline },
    { 0x00065610u, "class_22adf4_delete", sub_00065610, memory_glue_class_22adf4_delete, RET_INT, memory_writes_decline },
    { 0x00062F10u, "class_235160_delete", sub_00062F10, memory_glue_class_235160_delete, RET_INT, memory_writes_decline },
    { 0x00044590u, "class_229328_delete", sub_00044590, memory_glue_class_229328_delete, RET_INT, memory_writes_decline },
    { 0x00030220u, "class_228388_delete", sub_00030220, memory_glue_class_228388_delete, RET_INT, memory_writes_decline },
    { 0x000D9A70u, "class_23389c_delete", sub_000D9A70, memory_glue_class_23389c_delete, RET_INT, memory_writes_class_23389c_delete },
    { 0x000DE820u, "six_lists_delete", sub_000DE820, memory_glue_six_lists_delete, RET_INT, memory_writes_six_lists_delete },
    { 0x00181580u, "class_23d78c_delete", sub_00181580, memory_glue_class_23d78c_delete, RET_INT, memory_writes_vtable_only_delete },
    { 0x000BBA10u, "one_word_object_delete", sub_000BBA10, memory_glue_one_word_object_delete, RET_INT, memory_writes_physics_one_word_delete },
    { 0x000BBCE0u, "two_part_object_delete", sub_000BBCE0, memory_glue_two_part_object_delete, RET_INT, memory_writes_two_part_object_delete },
    { 0x000BB940u, "physics_base_delete", sub_000BB940, memory_glue_physics_base_delete, RET_INT, memory_writes_physics_one_word_delete },
    { 0x00070D80u, "class_22bb38_delete", sub_00070D80, memory_glue_class_22bb38_delete, RET_INT, memory_writes_class_22bb38_delete },
    { 0x000D2860u, "class_233428_delete", sub_000D2860, memory_glue_class_233428_delete, RET_INT, memory_writes_class_233428_delete },
    { 0x001A2C80u, "class_2400a4_delete", sub_001A2C80, memory_glue_class_2400a4_delete, RET_INT, memory_writes_vtable_only_delete },
    { 0x00079D40u, "dword_array_destroy", sub_00079D40, memory_glue_dword_array_destroy, RET_INT, memory_writes_array_destroy },
    { 0x0009E610u, "record20_array_destroy", sub_0009E610, memory_glue_record20_array_destroy, RET_INT, memory_writes_record20_array_destroy },
    { 0x000373A0u, "owned_dword_array_destroy", sub_000373A0, memory_glue_owned_dword_array_destroy, RET_INT, memory_writes_owned_dword_array_destroy },
    { 0x001A0000u, "class_23ffa0_destroy", sub_001A0000, memory_glue_class_23ffa0_destroy, RET_INT, memory_writes_class_23ffa0_destroy },
    { 0x0003A5B0u, "class_228a70_destroy", sub_0003A5B0, memory_glue_class_228a70_destroy, RET_INT, memory_writes_class_228a70_destroy },
    { 0x00037180u, "class_2289fc_destroy", sub_00037180, memory_glue_class_2289fc_destroy, RET_VOID, memory_writes_class_2289fc_destroy },
    { 0x00037030u, "class_2289fc_construct", sub_00037030, memory_glue_class_2289fc_construct, RET_INT, memory_writes_decline },
    { 0x0002EA20u, "hash_table24_construct", sub_0002EA20, memory_glue_hash_table24_construct, RET_INT, memory_writes_hash_table24_construct },
    { 0x0002FFF0u, "near_entries_refresh", sub_0002FFF0, memory_glue_near_entries_refresh, RET_VOID, objects_writes_decline },
    { 0x00039320u, "word_vector_object_copy", sub_00039320, memory_glue_word_vector_object_copy, RET_INT, objects_writes_decline },
    { 0x00039B30u, "keyed_vector_insert_at", sub_00039B30, memory_glue_keyed_vector_insert_at, RET_INT, memory_writes_decline },
    { 0x00039120u, "keyed_word_add", sub_00039120, memory_glue_keyed_word_add, RET_VOID, memory_writes_decline },
    { 0x000390C0u, "keyed_pair_add", sub_000390C0, memory_glue_keyed_pair_add, RET_VOID, memory_writes_decline },
    { 0x00039060u, "keyed_five_add", sub_00039060, memory_glue_keyed_five_add, RET_VOID, memory_writes_decline },
    { 0x0003A5F0u, "word_vector_object_from_vector", sub_0003A5F0, memory_glue_word_vector_object_from_vector, RET_INT, objects_writes_decline },
    { 0x000CC390u, "three_arrays_destroy", sub_000CC390, memory_glue_three_arrays_destroy, RET_INT, memory_writes_three_arrays_destroy },
    { 0x000FBA40u, "four_parts_destroy", sub_000FBA40, memory_glue_four_parts_destroy, RET_VOID, memory_writes_decline },
    { 0x000CC0D0u, "three_arrays_construct", sub_000CC0D0, memory_glue_three_arrays_construct, RET_INT, memory_writes_three_arrays_construct },
    { 0x000CC700u, "animator_construct", sub_000CC700, memory_glue_animator_construct, RET_INT, memory_writes_animator_construct },
    { 0x00095250u, "dword3_array_destroy", sub_00095250, memory_glue_dword3_array_destroy, RET_INT, memory_writes_array_destroy },
    { 0x000BA420u, "body_saved_motion", sub_000BA420, small_glue_body_saved_motion, RET_INT, small_writes_none },
    { 0x0012C610u, "wrapped_body_is_fixed", sub_0012C610, small_glue_wrapped_body_is_fixed, RET_INT, small_writes_none },
    { 0x001250C0u, "body_pair_push", sub_001250C0, small_glue_body_pair_push, RET_VOID, small_writes_decline },
    { 0x00124F40u, "body_pair_set_in_world", sub_00124F40, small_glue_body_pair_set_in_world, RET_INT, small_writes_decline },
    { 0x0011C760u, "start_noted_as_base", sub_0011C760, small_glue_start_noted_as_base, RET_INT, small_writes_decline },
    { 0x00124AE0u, "body_pair_set_owner_and_layer", sub_00124AE0, small_glue_body_pair_set_owner_and_layer, RET_INT, small_writes_decline },
    { 0x00124910u, "body_pair_set_free", sub_00124910, small_glue_body_pair_set_free, RET_INT, small_writes_decline },
    { 0x00124930u, "body_pair_is_free", sub_00124930, small_glue_body_pair_is_free, RET_INT, small_writes_none },
    { 0x001355F0u, "led_proxy_body_is_free", sub_001355F0, small_glue_led_proxy_body_is_free, RET_INT, small_writes_none },
    { 0x0012AB50u, "body_set_collision_group", sub_0012AB50, small_glue_body_set_collision_group, RET_VOID, small_writes_decline },
    { 0x0012AB10u, "body_set_layer", sub_0012AB10, small_glue_body_set_layer, RET_INT, small_writes_decline },
    { 0x00132530u, "body_create_with_own_shape", sub_00132530, small_glue_body_create_with_own_shape, RET_INT, small_writes_decline },
    { 0x000B9250u, "class_count_members", sub_000B9250, small_glue_class_count_members, RET_INT, small_writes_none },
    { 0x000B9210u, "class_member_at", sub_000B9210, small_glue_class_member_at, RET_INT, small_writes_none },
    { 0x000B92A0u, "class_object_act", sub_000B92A0, small_glue_class_object_act, RET_VOID, small_writes_decline },
    { 0x000B9280u, "class_object_answer", sub_000B9280, small_glue_class_object_answer, RET_INT, small_writes_decline },
    { 0x000B94D0u, "class_find_pointers", sub_000B94D0, small_glue_class_find_pointers, RET_VOID, small_writes_decline },
    { 0x001198C0u, "base_take_message", sub_001198C0, small_glue_base_take_message, RET_VOID, small_writes_decline },
    { 0x0012C5F0u, "wrapped_body_is_keyframed", sub_0012C5F0, small_glue_wrapped_body_is_keyframed, RET_INT, small_writes_none },
    { 0x000112F0u, "behaviour_value", sub_000112F0, abilities_glue_behaviour_value, RET_INT, abilities_writes_none },
    { 0x0010DFE0u, "attachments_set_shown", sub_0010DFE0, attach_glue_attachments_set_shown, RET_VOID, attach_writes_attachments_set_shown },
    { 0x0010DFA0u, "attachments_set_switch", sub_0010DFA0, attach_glue_attachments_set_switch, RET_VOID, attach_writes_decline },
    { 0x0010E020u, "attachment_remove", sub_0010E020, attach_glue_attachment_remove, RET_VOID, attach_writes_decline },
    { 0x0010EAB0u, "forward_set_switch", sub_0010EAB0, attach_glue_forward_set_switch, RET_VOID, attach_writes_decline },
    { 0x0010EAC0u, "forward_set_shown", sub_0010EAC0, attach_glue_forward_set_shown, RET_VOID, attach_writes_forward_set_shown },
    { 0x0010EAD0u, "forward_method_0x08", sub_0010EAD0, attach_glue_forward_method_0x08, RET_VOID, attach_writes_decline },
    { 0x00107F70u, "fixed_to_bone_place", sub_00107F70, attach_glue_fixed_to_bone_place, RET_VOID, attach_writes_fixed_to_bone_place },
    { 0x0010DEC0u, "node_assign", sub_0010DEC0, attach_glue_node_assign, RET_INT, attach_writes_node_assign },
    { 0x00109710u, "prop_set_shown", sub_00109710, attach_glue_prop_set_shown, RET_VOID, attach_writes_prop_set_shown },
    { 0x00081790u, "actor_set_shown", sub_00081790, attach_glue_actor_set_shown, RET_VOID, attach_writes_actor_set_shown },
    { 0x0010E1B0u, "attachment_hang", sub_0010E1B0, attach_glue_attachment_hang, RET_AL, attach_writes_decline },
    { 0x0010A300u, "hung_objects_delete", sub_0010A300, attach_glue_hung_objects_delete, RET_VOID, attach_writes_decline },
    { 0x0010E110u, "attachments_message", sub_0010E110, attach_glue_attachments_message, RET_VOID, attach_writes_decline },
    { 0x00081760u, "attachment_show", sub_00081760, attach_glue_attachment_show, RET_VOID, attach_writes_decline },
    { 0x0010E0C0u, "attachments_follow", sub_0010E0C0, attach_glue_attachments_follow, RET_VOID, attach_writes_decline },
    { 0x0010E080u, "attachments_clear", sub_0010E080, attach_glue_attachments_clear, RET_INT, attach_writes_attachments_clear },
};
#define N_ROUTINES ((int)(sizeof k_routines / sizeof k_routines[0]))

typedef struct {
    unsigned long long calls, mismatches;
    unsigned long long skipped;  /* run as the original only: too deep or too large to snapshot */
    unsigned long long nested;   /* too deep, but inside a compared call of the same routine,
                                    whose readable run did this part by plain recursion and
                                    whose compare covers it: not skipped */
    unsigned logged;
} Stats;
static Stats s_stats[N_ROUTINES];
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;

enum { MODE_OFF, MODE_SHADOW, MODE_ON, MODE_SHADOW_ALL, MODE_TRACE, MODE_CAPTURE, MODE_REPLAY };
void dah_readable_capture_call(int i);   /* replay.c */
static void leaflog_init(void);   /* DAH_READABLE_LEAFLOG, below */
static int s_mode = -1;
static unsigned char s_enabled[N_ROUTINES];
/* DAH_READABLE_BREAK=va,va,... or "all": harness self-test. Corrupts those
 * routines' readable results; the game keeps the generated ones, so several
 * can be broken in one run, each counted on its own. */
static unsigned char s_break[4096];  /* >= TRAMP_POOL */

/* ---- register file ---- */
typedef struct {
    uint32_t eax, ecx, edx, ebx, esi, edi, ebp, seh_ebp, esp, eflags;
    double fp[8];
    int fp_top;
} Regs;

static void regs_save(Regs *r)
{
    r->eax = g_eax; r->ecx = g_ecx; r->edx = g_edx; r->ebx = g_ebx;
    r->esi = g_esi; r->edi = g_edi; r->ebp = g_ebp; r->seh_ebp = g_seh_ebp;
    r->esp = g_esp; r->eflags = g_eflags;
    memcpy(r->fp, g_fp_stack, sizeof r->fp);
    r->fp_top = g_fp_top;
}

static void regs_load(const Regs *r)
{
    g_eax = r->eax; g_ecx = r->ecx; g_edx = r->edx; g_ebx = r->ebx;
    g_esi = r->esi; g_edi = r->edi; g_ebp = r->ebp; g_seh_ebp = r->seh_ebp;
    g_esp = r->esp; g_eflags = r->eflags;
    memcpy(g_fp_stack, r->fp, sizeof r->fp);
    g_fp_top = r->fp_top;
}

/* ---- memory snapshots of the declared ranges ---- */
#define MAX_RANGES (READABLE_MAX_RANGES + 1)   /* + the stack arguments */
#define SNAP_BYTES 512
#define STACK_ARGS 64          /* bytes above the return address compared */
#define SHADOW_DEPTH 8         /* nested compared calls per thread */

/* The declared ranges and their bytes, packed one after another in a pool. */
typedef struct {
    GuestRange r[MAX_RANGES];
    uint32_t off[MAX_RANGES];
    int n;
    uint8_t pool[READABLE_SNAP_BYTES + STACK_ARGS];
} Snap;

/* Lay the ranges out in the pool; 0 when they do not fit. */
static int snap_layout(Snap *s)
{
    uint32_t used = 0;
    for (int i = 0; i < s->n; i++) {
        if (used + s->r[i].len > sizeof s->pool)
            return 0;
        s->off[i] = used;
        used += s->r[i].len;
    }
    return 1;
}

static uint8_t *snap_bytes(Snap *s, int i) { return s->pool + s->off[i]; }

static void snap_take(Snap *s)
{
    int i;
    for (i = 0; i < s->n; i++)
        memcpy(snap_bytes(s, i), GUEST(uint8_t, s->r[i].va), s->r[i].len);
}

static void snap_put(Snap *s)
{
    int i;
    for (i = 0; i < s->n; i++)
        memcpy(GUEST(uint8_t, s->r[i].va), snap_bytes(s, i), s->r[i].len);
}

/* Every indirect call of the game asks (dah_readable_lookup), so not a walk through the table: on a
 * Quest 2 that walk was 79% of the main thread. Open addressing over the first row of each address;
 * init_mode fills it before anything asks. */
#define INDEX_BITS  13
#define INDEX_SLOTS (1u << INDEX_BITS)
static struct { uint32_t va; int row; } s_index[INDEX_SLOTS];   /* row + 1, 0: free */
_Static_assert(N_ROUTINES < (int)INDEX_SLOTS / 2, "raise INDEX_BITS");

static uint32_t index_slot(uint32_t va)
{
    uint32_t k = (va * 2654435761u) >> (32 - INDEX_BITS);
    while (s_index[k].row && s_index[k].va != va)
        k = (k + 1u) & (INDEX_SLOTS - 1u);
    return k;
}

static void index_fill(void)
{
    for (int i = 0; i < N_ROUTINES; i++) {
        const uint32_t k = index_slot(k_routines[i].va);
        if (!s_index[k].row) {
            s_index[k].va = k_routines[i].va;
            s_index[k].row = i + 1;
        }
    }
}

static int routine_index(uint32_t va) { return s_index[index_slot(va)].row - 1; }

static uint32_t RD32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

static void report(int i, const Regs *in, const Regs *a, const Regs *b,
                   const char *what, uint32_t at)
{
    const ReadableRoutine *rt = &k_routines[i];

    fprintf(stderr, "[READABLE] MISMATCH %s (0x%08X) in %s",
            rt->name, rt->va, what);
    if (at) fprintf(stderr, " at 0x%08X", at);
    fprintf(stderr, "\n[READABLE]   entry: ecx=%08X edx=%08X esp=%08X args=%08X %08X %08X %08X %08X %08X %08X\n",
            in->ecx, in->edx, in->esp, GUEST_U32(in->esp + 4), GUEST_U32(in->esp + 8),
            GUEST_U32(in->esp + 12), GUEST_U32(in->esp + 16), GUEST_U32(in->esp + 20),
            GUEST_U32(in->esp + 24), GUEST_U32(in->esp + 28));
    fprintf(stderr, "[READABLE]   lifted:   eax=%08X esp=%08X st0=%.9g top=%d\n",
            a->eax, a->esp, a->fp[a->fp_top & 7], a->fp_top);
    fprintf(stderr, "[READABLE]   readable: eax=%08X esp=%08X st0=%.9g top=%d\n",
            b->eax, b->esp, b->fp[b->fp_top & 7], b->fp_top);
}

static void print_summary_locked(const char *when, int locked);
static void print_summary(const char *when) { print_summary_locked(when, 1); }

/* main.c's SIGTERM/SIGINT handler: `timeout` ends every gate run with SIGTERM, which
 * skips atexit, and the periodic summary prints only when a compared routine runs
 * and 30 s have passed. A routine called in one burst (a level load) was never
 * reported, and a mismatch after a routine's last summary went uncounted. This
 * prints the final counts. A handler must not wait on a lock the thread it
 * interrupted may hold: it takes s_mu only if free. */
void dah_readable_terminate_summary(void)
{
    if (s_mode == MODE_SHADOW || s_mode == MODE_SHADOW_ALL || s_mode == MODE_ON
        || s_mode == MODE_TRACE)
        print_summary_locked("final", 0);
}

static void print_summary_locked(const char *when, int locked)
{
    int i, held;
    held = locked ? (pthread_mutex_lock(&s_mu), 1) : pthread_mutex_trylock(&s_mu) == 0;
    for (i = 0; i < N_ROUTINES; i++) {
        if (!s_enabled[i]) continue;
        fprintf(stderr, "[READABLE] %s %-20s 0x%08X calls=%llu mismatches=%llu mode=%s skipped=%llu nested=%llu\n",
                when, k_routines[i].name, k_routines[i].va, s_stats[i].calls,
                s_stats[i].mismatches,
                s_mode == MODE_SHADOW ? "shadow" : s_mode == MODE_SHADOW_ALL ? "shadow-all"
                : s_mode == MODE_TRACE ? "trace" : s_mode == MODE_ON ? "on" : "off",
                s_stats[i].skipped, s_stats[i].nested);
    }
    if (held) pthread_mutex_unlock(&s_mu);
    fflush(stderr);
}

static int s_full_selftest;            /* DAH_READABLE_SNAP_SELFTEST: lifted vs lifted */
static int s_full_noswap;              /* DAH_READABLE_SNAP_NOSWAP: diagnostic: run the
                                          readable version on live memory, so a
                                          failure separates the copy from the code */
/* The set of addresses that differed, accumulated over every compared call.
 * Running a routine twice in one process perturbs allocator and lock
 * bookkeeping that the memory restore cannot rewind - the SELFTEST mode proves
 * which addresses those are, by running the lifted code against itself. A
 * readable port is faithful when its set is the SELFTEST set: compare the two
 * printed lists, and only the extras are real. */
#define SNAP_ADDR_SET 128
static uint32_t s_full_addrs[SNAP_ADDR_SET];
static int s_full_naddr, s_full_words;

static void at_exit_summary(void)
{
    print_summary("final");
    if (s_full_naddr || s_full_words) {
        int q;
        fprintf(stderr, "[READABLE] shadow-all%s: %d differing words over %d distinct "
                "addresses%s\n", s_full_selftest ? " SELFTEST" : "", s_full_words,
                s_full_naddr, s_full_naddr >= SNAP_ADDR_SET ? " (set capped)" : "");
        for (q = 0; q < s_full_naddr; q++)
            fprintf(stderr, "[READABLE]   %08X\n", s_full_addrs[q]);
    }
}

/* ---- whole-memory snapshot: for routines that cannot enumerate their writes ----
 *
 * shadow_call above snapshots only the ranges a routine declares through its
 * `writes` function, which is cheap but useless for a routine that reaches
 * through unported callees - it cannot list what they touch, and guessing wrong
 * means the unsnapshotted part is written twice. Such routines decline (return
 * -1) and are left unverified.
 *
 * DAH_READABLE=shadow-all snapshots the whole mapped guest memory instead, so
 * nothing has to be declared. It copies the pre-state into a private buffer,
 * points g_xbox_mem_offset at that copy and runs the readable version there -
 * every GUEST() deref and every lifted callee follows the offset, so the
 * readable version runs on a copy-on-write view of the title's memory and the
 * live state is never touched. The offset is restored, the lifted version runs
 * on the real memory, and the two results are compared. Nothing is written back
 * and nothing has to be rewound, which is the point: an in-place snapshot and
 * restore of this routine corrupted the run about a thousand frames later,
 * because restoring guest RAM does not rewind whatever its callees touched on
 * the host side. The cost is bandwidth (one 64 MB copy and one 64 MB compare),
 * so it is budgeted: DAH_READABLE_SNAP_CALLS calls, default 200, optionally
 * every DAH_READABLE_SNAP_EVERY-th call so the samples spread over the run.
 *
 * While the offset points at the copy, another thread reading guest memory
 * would read the copy too. The comparison holds a mutex and guest code runs on
 * one thread in practice, but this is a debug mode, not a shipping path.
 *
 * The callee's own stack frame is excluded from the memory comparison. Both
 * versions use it as scratch and neither owes the caller any value there, so
 * comparing it would report garbage as a mismatch. The window is generous
 * enough for the frames of everything the routine calls into.
 */
#define SNAP_FRAME_WINDOW 0x10000

extern void *xbox_GetMemoryBase(void);
extern size_t xbox_GetMappedSize(void);

static uint8_t *s_full_scratch;
static size_t s_full_size;
static int s_full_budget = 200;
static int s_full_every = 1;              /* DAH_READABLE_SNAP_EVERY: compare 1 call in N */
static int s_full_seen;
static pthread_mutex_t s_full_mu = PTHREAD_MUTEX_INITIALIZER;
static __thread int s_full_busy;

static int full_snap_open(void)
{
#ifdef _WIN32
    /* The whole-memory snapshot needs POSIX mmap/mprotect.  Do not pretend a
     * comparison happened: run the lifted routine, as an exhausted snapshot
     * budget does, and say why this debug mode is unavailable. */
    static int said;
    if (!said) {
        said = 1;
        fprintf(stderr, "[READABLE] shadow-all requires POSIX mmap; using the lifted routine on Windows\n");
    }
    s_full_budget = 0;
    return 0;
#else
    if (s_full_scratch)
        return s_full_budget > 0 && !s_full_busy;
    {
        const char *b = getenv("DAH_READABLE_SNAP_CALLS");
        if (b && b[0]) s_full_budget = atoi(b);
        {   /* Sampling every Nth call spreads the same budget over the whole run
             * instead of spending it on the first seconds of the level. */
            const char *e = getenv("DAH_READABLE_SNAP_EVERY");
            if (e && e[0]) s_full_every = atoi(e) > 0 ? atoi(e) : 1;
        }
        s_full_selftest = getenv("DAH_READABLE_SNAP_SELFTEST") != NULL;
        s_full_noswap = getenv("DAH_READABLE_SNAP_NOSWAP") != NULL;
        if (s_full_selftest)
            fprintf(stderr, "[READABLE] shadow-all SELFTEST: running the lifted "
                    "version twice; every mismatch here is a harness artifact\n");
        s_full_size = xbox_GetMappedSize();
        if (s_full_size == 0 || s_full_size > (size_t)1 << 31) {
            fprintf(stderr, "[READABLE] shadow-all: no usable memory map\n");
            s_full_budget = 0;
            return 0;
        }
        s_full_scratch = mmap(NULL, s_full_size + (size_t)sysconf(_SC_PAGESIZE),
                              PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (s_full_scratch == MAP_FAILED) {
            fprintf(stderr, "[READABLE] shadow-all: cannot map %zu MB\n", s_full_size >> 20);
            s_full_scratch = NULL;
            s_full_budget = 0;
            return 0;
        }
        /* A guard page after the copy: a write past the end of the mapped guest
         * range faults here with an address, instead of quietly corrupting the
         * host heap and showing up a thousand frames later as a wild call. The
         * real mapping would have faulted too; a malloc buffer would not. */
        mprotect(s_full_scratch + s_full_size, (size_t)sysconf(_SC_PAGESIZE), PROT_NONE);
        fprintf(stderr, "[READABLE] shadow-all: whole-memory snapshots of %zu MB, "
                "first %d calls per routine\n", s_full_size >> 20, s_full_budget);
    }
    return s_full_budget > 0 && !s_full_busy;
#endif
}

static void shadow_call_all(int i)
{
    const ReadableRoutine *rt = &k_routines[i];
    Regs in, a, b;
    uint8_t *const base = (uint8_t *)xbox_GetMemoryBase();
    int bad = 0;
    char what[64] = "";
    uint32_t at = 0;
    uint32_t shown[8];                  /* every differing address, up to 8 */
    uint32_t shown_x[8], shown_y[8];
    int n_shown = 0, total_diff = 0, k;
    size_t off, skip_lo, skip_hi;

    if (!base || ++s_full_seen % (s_full_every < 1 ? 1 : s_full_every) ||
        !full_snap_open() || pthread_mutex_trylock(&s_full_mu) != 0) {
        rt->lifted();       /* out of budget, nested, or another thread is in */
        return;
    }
    s_full_busy = 1;
    s_full_budget--;

    regs_save(&in);
    if (in.ecx >= s_full_size) {
        /* The title's heap pointers are mirror addresses (0x8xxxxxxx), and the
         * mirrors are mapped as one contiguous span with the base, so they are
         * valid in the live process but land far outside a copy of the RAM
         * window alone. Say so instead of faulting obscurely. */
        static int said;
        if (!said) { said = 1;
            fprintf(stderr, "[READABLE] shadow-all: entry ecx=%08X is outside the "
                    "copied 0..%zX range; the copy covers RAM only, not the mirrors\n",
                    in.ecx, s_full_size); }
        /* And then stop: comparing anyway is worse than not comparing. Every
         * write this routine makes goes through a mirror address, which lives
         * outside the copy, so the two versions cannot differ inside the region
         * being compared no matter what they do. A clean report would mean "looked
         * at the wrong memory", not "agreed" - and a mismatch report is no better,
         * since the only things visible in low RAM are the allocator and lock
         * counters, which differ for reasons unrelated to the routine. Run the
         * original: the trampoline has already replaced it, so returning without
         * running would delete its behaviour. Count it as skipped, the same
         * category as "too large to snapshot". */
        rt->lifted();
        s_stats[i].skipped++;
        s_full_busy = 0;
        pthread_mutex_unlock(&s_full_mu);
        return;
    }
    memcpy(s_full_scratch, base, s_full_size);      /* the pre-state, privately */
    {
        /* Point the whole title at the copy. Every guest deref follows the
         * offset, so the readable version - and everything it calls into -
         * runs against the copy and cannot disturb the live state. */
        const ptrdiff_t real_off = g_xbox_mem_offset;
        if (!s_full_noswap)
            g_xbox_mem_offset = (ptrdiff_t)(uintptr_t)s_full_scratch;
        if (s_full_selftest) rt->lifted();          /* control: same code twice */
        else rt->glue();
        if (!s_full_noswap)
            g_xbox_mem_offset = real_off;
    }
    regs_save(&b);
    regs_load(&in);
    rt->lifted();                                   /* the game keeps lifted's result */
    regs_save(&a);

    if (a.esp != b.esp) { bad = 1; strcpy(what, "esp"); }
    else if (a.ebx != b.ebx || a.esi != b.esi || a.edi != b.edi || a.ebp != b.ebp) {
        bad = 1; strcpy(what, "callee-saved registers");
    } else if (rt->ret == RET_INT && a.eax != b.eax) {
        bad = 1; strcpy(what, "eax");
    } else if (rt->ret == RET_AL && (a.eax & 0xFFu) != (b.eax & 0xFFu)) {
        bad = 1; strcpy(what, "al");
    } else if (rt->ret == RET_ST0 &&
               (a.fp_top != b.fp_top ||
                memcmp(&a.fp[a.fp_top & 7], &b.fp[b.fp_top & 7], sizeof(double)))) {
        bad = 1; strcpy(what, "ST0");
    } else {
        /* base now holds the lifted result, s_full_scratch the readable one,
         * both from the same pre-state. Compare 4 bytes at a time; the callee's
         * own frame is scratch and is skipped. */
        skip_lo = (size_t)b.esp - (b.esp > SNAP_FRAME_WINDOW ? SNAP_FRAME_WINDOW : 0);
        skip_hi = (size_t)b.esp;
        if (skip_hi > s_full_size) { skip_hi = s_full_size; skip_lo = s_full_size; }
        for (off = 0; off + 4 <= s_full_size; off += 4) {
            uint32_t x, y;
            if (off >= skip_lo && off < skip_hi) { off = skip_hi - 4; continue; }
            memcpy(&x, s_full_scratch + off, 4);
            memcpy(&y, base + off, 4);
            if (x != y) {
                if (!bad) { bad = 1; at = (uint32_t)off; strcpy(what, "memory"); }
                total_diff++;
                if (n_shown < 8) {
                    shown[n_shown] = (uint32_t)off; shown_x[n_shown] = x; shown_y[n_shown] = y;
                    n_shown++;
                }
            }
        }
    }

    s_full_busy = 0;
    pthread_mutex_unlock(&s_full_mu);

    pthread_mutex_lock(&s_mu);
    s_full_words += total_diff;
    for (k = 0; k < n_shown; k++) {
        int q, seen = 0;
        for (q = 0; q < s_full_naddr; q++)
            if (s_full_addrs[q] == shown[k]) { seen = 1; break; }
        if (!seen && s_full_naddr < SNAP_ADDR_SET)
            s_full_addrs[s_full_naddr++] = shown[k];
    }
    pthread_mutex_unlock(&s_mu);

    pthread_mutex_lock(&s_mu);
    s_stats[i].calls++;
    if (bad) {
        s_stats[i].mismatches++;
        if (s_stats[i].logged < 5) {
            s_stats[i].logged++;
            pthread_mutex_unlock(&s_mu);
            report(i, &in, &a, &b, what, at);
            if (what[0] == 'm') {
                int q;
                fprintf(stderr, "[READABLE]   %d differing words; lifted -> readable:\n", total_diff);
                for (q = 0; q < n_shown; q++)
                    fprintf(stderr, "[READABLE]     %08X: %08X -> %08X\n",
                            shown[q], shown_y[q], shown_x[q]);
            }
            pthread_mutex_lock(&s_mu);
        }
    }
    pthread_mutex_unlock(&s_mu);

    {   /* periodic summary, so a run killed by a timeout still reports coverage */
        static time_t last;
        time_t now = time(NULL);
        if (now - last >= 30) {
            last = now;
            print_summary("summary");
        }
    }
}

/* One shadowed call. Entry state = the caller's: return address at [esp]. */
static void shadow_call(int i)
{
    const ReadableRoutine *rt = &k_routines[i];
    Regs in, a, b;
    /* One snapshot pair per nesting level: a routine compared here may call
     * another compared routine (from its generated code, or through
     * guest_call), which comes back in here before this level is finished.
     * Large, so per-thread storage rather than the host stack. */
    static __thread Snap s_pre[SHADOW_DEPTH], s_after[SHADOW_DEPTH];
    static __thread int s_depth;
    static __thread int s_open[SHADOW_DEPTH];   /* the routine compared at each level */
    int k, bad = 0, bad_reported = 0, recursive = 0;
    char what[64] = "";
    uint32_t at = 0;

    if (s_depth >= SHADOW_DEPTH) {           /* too deep: run the reference only */
        for (k = 0; k < s_depth; k++)
            recursive |= s_open[k] == i;
        pthread_mutex_lock(&s_mu);
        if (recursive) s_stats[i].nested++;
        else s_stats[i].skipped++;
        pthread_mutex_unlock(&s_mu);
        rt->lifted();
        return;
    }
    s_open[s_depth] = i;
    s_depth++;
    Snap *const pre_p = &s_pre[s_depth - 1], *const after_p = &s_after[s_depth - 1];
#define pre (*pre_p)
#define after_b (*after_p)

    regs_save(&in);
    pre.n = rt->writes ? rt->writes(pre.r, MAX_RANGES - 1) : 0;
    regs_load(&in);              /* a writes function may query guest code (guest_call) */
    if (pre.n >= 0 && guest_ranges_bytes(pre.r, pre.n) > READABLE_SNAP_BYTES)
        pre.n = -1;              /* more bytes than the pool holds */
    if (pre.n < 0) {
        /* The writes function says this call writes more than the snapshots
         * can hold. Running both versions would leave the unsnapshotted part
         * written twice (fatal for an in-place shift), so run the original
         * only. Not counted as a call; counted as skipped. */
        s_depth--;
        pthread_mutex_lock(&s_mu);
        s_stats[i].skipped++;
        pthread_mutex_unlock(&s_mu);
        rt->lifted();
        return;
    }
    for (k = 0; k < pre.n; k++)
        if (pre.r[k].len > SNAP_BYTES) pre.r[k].len = SNAP_BYTES;
    pre.r[pre.n].va = in.esp + 4;          /* the arguments */
    pre.r[pre.n].len = STACK_ARGS;
    pre.n++;
    snap_layout(&pre);           /* fits: the bytes were checked above */
    snap_take(&pre);

    /* Readable first, then the lifted version: the game keeps the latter. */
    rt->glue();
    if (s_break[i]) {            /* negative control: DAH_READABLE_BREAK */
        if (rt->ret == RET_INT || rt->ret == RET_AL) g_eax ^= 1u;
        else if (rt->ret == RET_ST0) {   /* flip the lowest bit: visible for 0 too */
            uint64_t bits;
            memcpy(&bits, &g_fp_stack[g_fp_top & 7], 8);
            bits ^= 1u;
            memcpy(&g_fp_stack[g_fp_top & 7], &bits, 8);
        }
        else if (pre.n > 1) GUEST(uint8_t, pre.r[0].va)[0] ^= 1u;
    }
    regs_save(&b);
    after_b = pre;
    snap_take(&after_b);

    regs_load(&in);
    snap_put(&pre);
    rt->lifted();
    regs_save(&a);

    if (a.esp != b.esp) { bad = 1; strcpy(what, "esp"); }
    else if (a.ebx != b.ebx || a.esi != b.esi || a.edi != b.edi || a.ebp != b.ebp) {
        bad = 1; strcpy(what, "callee-saved registers");
    } else if (rt->ret == RET_INT && a.eax != b.eax) {
        bad = 1; strcpy(what, "eax");
    } else if (rt->ret == RET_AL && (a.eax & 0xFFu) != (b.eax & 0xFFu)) {
        bad = 1; strcpy(what, "al");
    } else if (rt->ret == RET_ST0 &&
               (a.fp_top != b.fp_top ||
                memcmp(&a.fp[a.fp_top & 7], &b.fp[b.fp_top & 7], sizeof(double)))) {
        bad = 1; strcpy(what, "ST0");
    } else {
        uint32_t va_a = 0, va_b = 0;   /* the word at the diff, each side */
        for (k = 0; k < pre.n && !bad; k++) {
            const uint8_t *now = GUEST(const uint8_t, pre.r[k].va);
            uint32_t off;
            for (off = 0; off < pre.r[k].len; off++)
                if (now[off] != snap_bytes(&after_b, k)[off]) {
                    bad = 1; at = pre.r[k].va + off;
                    strcpy(what, k == pre.n - 1 ? "stack arguments" : "memory");
                    memcpy(&va_a, now + off, 4);
                    memcpy(&va_b, snap_bytes(&after_b, k) + off, 4);
                    break;
                }
        }
        if (bad) {
            report(i, &in, &a, &b, what, at);
            fprintf(stderr, "[READABLE]   word at %08X: lifted=%08X readable=%08X\n",
                    at, va_a, va_b);
            {
                const uint8_t *now = GUEST(const uint8_t, pre.r[0].va);
                uint32_t q;
                fprintf(stderr, "[READABLE]   range0 %08X lifted:  ", pre.r[0].va);
                for (q = 0; q + 4 <= pre.r[0].len; q += 4) fprintf(stderr, "%08X ", RD32(now + q));
                fprintf(stderr, "\n[READABLE]   range0 readable:");
                for (q = 0; q + 4 <= pre.r[0].len; q += 4) fprintf(stderr, " %08X", RD32(snap_bytes(&after_b, 0) + q));
                fprintf(stderr, "\n");
            }
            bad_reported = 1;
        }
    }

#undef pre
#undef after_b
    s_depth--;

    pthread_mutex_lock(&s_mu);
    s_stats[i].calls++;
    if (bad) {
        s_stats[i].mismatches++;
        if (s_stats[i].logged < 5) {
            s_stats[i].logged++;
            if (!bad_reported) {
                pthread_mutex_unlock(&s_mu);
                report(i, &in, &a, &b, what, at);
                pthread_mutex_lock(&s_mu);
            }
        }
    }
    pthread_mutex_unlock(&s_mu);

    {   /* periodic summary, from whichever thread gets there */
        static time_t last;
        time_t now = time(NULL);
        if (now - last >= 30) {
            last = now;
            print_summary("summary");
        }
    }
}

/* ---- call-trace shadow: DAH_READABLE=trace ----
 *
 * For routines that mostly orchestrate - a state handler that requests states,
 * starts clips, plays sounds - neither comparison above works: the declared-range
 * shadow would run every callee twice (two sounds, two allocations), and shadow-all
 * cannot isolate a copy while other threads run (docs/HANDOFF.md). This mode runs the
 * callees once:
 *
 *   1. the lifted routine runs live. Each call it makes directly (depth 1) passes a
 *      recording trampoline: target, ecx, 8 stack words, eax, an x87 result if it
 *      left one, and the watched span (the routine's object, from ecx) before and
 *      after - then the real callee runs, once.
 *   2. the span is put back and the readable routine runs with guest_call answering
 *      from the recording: each call must name the same target, ecx and arguments as
 *      the next recorded one, and gets the recorded result and the recorded change to
 *      the span instead of running.
 *   3. compared: the call sequence (none missing, none extra), the registers, and the
 *      span's bytes. The game keeps the lifted result.
 *
 * What it does not see: a write the readable routine makes outside the span, and a
 * read it makes of memory a callee changed outside the span (it sees the value after
 * the lifted run). The first is a missed mismatch; the second shows up as a false
 * one. So the span is a list: DAH_READABLE_TRACE_SPAN="0x114,0x28:0x58,0x28/0x8:0x1E0"
 * watches 0x114 bytes at ecx, 0x58 at [ecx+0x28], 0x1E0 at [[ecx+0x28]+0x8] - each
 * entry a path of offsets from ecx, '/' following a pointer, then ':' and a length
 * (a bare length is ecx itself). A null pointer on a path drops that range. Default:
 * 0x200 bytes at ecx.
 */
/* Both limits can be raised for a test build (-DTRACE_SPAN_MAX=0x10000): two buffers of their product. */
#ifndef TRACE_MAX_CALLS
#define TRACE_MAX_CALLS 256   /* 0x0CB490 on a large clip makes ~100 depth-1 calls */
#endif
#define TRACE_ARGS 8
#ifndef TRACE_SPAN_MAX
#define TRACE_SPAN_MAX 0x2000      /* all watched ranges together */
#endif
#define TRACE_PATHS_MAX 1024
#define TRACE_RANGES 24
typedef struct {
    uint32_t va, ecx, args[TRACE_ARGS], eax;
    int pushed;                 /* left one more value on the x87 stack */
    double st0;
} TraceCall;
static TraceCall s_tr[TRACE_MAX_CALLS];
static uint8_t s_tr_pre[TRACE_MAX_CALLS][TRACE_SPAN_MAX], s_tr_post[TRACE_MAX_CALLS][TRACE_SPAN_MAX];
static int s_tr_n, s_tr_k, s_tr_overflow, s_tr_bad;
static char s_tr_why[160];
static uint32_t s_tr_span = 0x200;        /* total bytes watched this call */
static char s_tr_paths[TRACE_PATHS_MAX] = "0x200";
static int s_tr_nr;
static uint32_t s_tr_rb[TRACE_RANGES], s_tr_rl[TRACE_RANGES];   /* guest base, length */
/* DAH_READABLE_TRACE_FRAME=n: also watch the n bytes below esp at entry, the
 * routine's own stack frame. Callees write results through pointers into it
 * (out-parameters, vectors scaled in place), so it is replayed like any range;
 * but it is NOT compared at the end - the lifted routine's pushes, saved
 * registers and callee frames live there and the readable one has none of them.
 * s_tr_frame_r is its range index, -1 when off. */
static uint32_t s_tr_frame;
static int s_tr_frame_r = -1;

/* A path can start from a field nobody has set yet: only follow and watch what is in the console's
 * 64 MiB (at 0 and again at 0x80000000). */
static int trace_in_ram(uint32_t va, uint32_t len)
{
    const uint32_t at = va & 0x7FFFFFFFu;
    return len <= 0x04000000u && at <= 0x04000000u - len;
}

/* resolve the watched ranges for this call from ecx (and esp, for the frame) */
static void trace_ranges(uint32_t ecx, uint32_t esp)
{
    char buf[TRACE_PATHS_MAX], *tok, *save = NULL;
    uint32_t total = 0;
    int dropped = 0;
    static int warned;
    s_tr_nr = 0;
    snprintf(buf, sizeof buf, "%s", s_tr_paths);
    for (tok = strtok_r(buf, ",", &save); tok && s_tr_nr < TRACE_RANGES;
         tok = strtok_r(NULL, ",", &save)) {
        /* [@ADDR][/]off/off...[+off]:len - from ecx, or from an absolute address
         * with '@', or from the value of stack argument N with '$N'; each '/'-separated offset is followed as a pointer: p = [p + off];
         * a final "+off" is added without following it. A bare number is a length
         * from ecx. */
        char *colon = strchr(tok, ':');
        uint32_t p = ecx, len;
        if (colon) {
            *colon = 0;
            len = (uint32_t)strtoul(colon + 1, NULL, 0);
            char *path = tok, *s2 = NULL, *step, *plus = strchr(tok, '+');
            uint32_t add = 0;
            if (plus) {                          /* a final "+off": added, not followed */
                *plus = 0;
                add = (uint32_t)strtoul(plus + 1, NULL, 0);
            }
            if (*path == '@') {
                p = (uint32_t)strtoul(path + 1, &path, 0);
            } else if (*path == '$') {           /* "$N": the N-th stack argument's value */
                p = GUEST_U32(esp + 4u + 4u * (uint32_t)strtoul(path + 1, &path, 0));
            }
            for (step = strtok_r(path, "/", &s2); step && p; step = strtok_r(NULL, "/", &s2)) {
                const uint32_t at = p + (uint32_t)strtoul(step, NULL, 0);
                p = trace_in_ram(at, 4) ? GUEST_U32(at) : 0;
            }
            if (p) p += add;
        } else {
            len = (uint32_t)strtoul(tok, NULL, 0);
        }
        if (!p || !len)
            continue;                            /* a null pointer on the path: nothing to watch */
        if (!trace_in_ram(p, len))
            continue;
        if (total + len > TRACE_SPAN_MAX) {
            dropped++;
            continue;
        }
        s_tr_rb[s_tr_nr] = p; s_tr_rl[s_tr_nr] = len; s_tr_nr++;
        total += len;
    }
    s_tr_frame_r = -1;
    /* the frame runs up through the return address and the 0x40-byte argument
     * area, so a callee writing a caller's argument slot through a pointer (0x54680
     * hands &a3 to 0x54060) is replayed too; that area is compared on its own */
    if (tok)
        dropped++;                               /* more ranges than TRACE_RANGES */
    if (s_tr_frame && s_tr_nr < TRACE_RANGES && total + s_tr_frame + 0x44u <= TRACE_SPAN_MAX) {
        s_tr_frame_r = s_tr_nr;
        s_tr_rb[s_tr_nr] = esp - s_tr_frame; s_tr_rl[s_tr_nr] = s_tr_frame + 0x44u; s_tr_nr++;
        total += s_tr_frame + 0x44u;
    } else if (s_tr_frame) {
        dropped++;
    }
    /* A range left out is a comparison silently not made: say so, every run. */
    if (dropped && !warned) {
        warned = 1;
        fprintf(stderr, "Warning: DAH_READABLE trace: %d watched range(s) left out (over %d ranges "
                        "or 0x%X bytes, frame included); the comparison does not cover them\n",
                dropped, TRACE_RANGES, TRACE_SPAN_MAX);
    }
    s_tr_span = total;
}

/* the watched ranges, packed into / unpacked from one buffer */
static void trace_save(uint8_t *dst)
{
    for (int r = 0; r < s_tr_nr; r++) {
        memcpy(dst, GUEST(uint8_t, s_tr_rb[r]), s_tr_rl[r]);
        dst += s_tr_rl[r];
    }
}

static void trace_load(const uint8_t *src)
{
    for (int r = 0; r < s_tr_nr; r++) {
        memcpy(GUEST(uint8_t, s_tr_rb[r]), src, s_tr_rl[r]);
        src += s_tr_rl[r];
    }
}

/* the guest address of packed offset o, for a report */
static uint32_t trace_addr(uint32_t o, int *range)
{
    for (int r = 0; r < s_tr_nr; r++) {
        if (o < s_tr_rl[r]) { *range = r; return s_tr_rb[r] + o; }
        o -= s_tr_rl[r];
    }
    *range = -1;
    return 0;
}
static pthread_mutex_t s_tr_mu = PTHREAD_MUTEX_INITIALIZER;
static __thread int s_tr_record, s_tr_depth, s_tr_busy;
static __thread uint32_t s_tr_pending_va;
__thread int g_readable_replay;

extern guest_fn recomp_lookup_kernel(uint32_t);

static void trace_rec_tramp(void)
{
    const uint32_t va = s_tr_pending_va, esp0 = g_esp;
    guest_fn real;
    TraceCall *c = s_tr_n < TRACE_MAX_CALLS ? &s_tr[s_tr_n] : NULL;
    int top0 = g_fp_top;

    s_tr_depth++;                        /* nested calls resolve normally */
    real = recomp_lookup_manual(va);
    if (!real) real = recomp_lookup(va);
    if (!real) real = recomp_lookup_kernel(va);
    if (c) {
        c->va = va; c->ecx = g_ecx;
        for (int k = 0; k < TRACE_ARGS; k++)
            c->args[k] = GUEST_U32(esp0 + 4u + 4u * (uint32_t)k);
        trace_save(s_tr_pre[s_tr_n]);
    } else {
        s_tr_overflow = 1;
    }
    if (real) real();
    s_tr_depth--;
    if (c) {
        c->eax = g_eax;
        c->pushed = g_fp_top == ((top0 + 7) & 7);
        c->st0 = g_fp_stack[g_fp_top & 7];
        trace_save(s_tr_post[s_tr_n]);
        s_tr_n++;
    }
}

#include <stdarg.h>
static void trace_fail(const char *fmt, ...)
{
    if (!s_tr_bad) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(s_tr_why, sizeof s_tr_why, fmt, ap);
        va_end(ap);
    }
    s_tr_bad = 1;
}

uint32_t readable_replay_call(uint32_t va, uint32_t ecx, unsigned nargs, const uint32_t *args)
{
    const int k = s_tr_k++;
    if (k >= s_tr_n) {
        trace_fail("call %u to %08X: the lifted routine made only %u calls", (uint32_t)k, va, (uint32_t)s_tr_n);
        g_eax = 0;
        return 0;
    }
    const TraceCall *c = &s_tr[k];
    if (c->va != va)
        trace_fail("call %u: lifted called %08X, readable %08X", (uint32_t)k, c->va, va);
    else if (ecx != 0 && c->ecx != ecx)   /* ecx 0: a cdecl callee, no `this` */
        trace_fail("call %u to %08X: ecx lifted %08X readable %08X", (uint32_t)k, va, c->ecx, ecx);
    for (unsigned a = 0; a < nargs && a < TRACE_ARGS; a++)
        if (c->args[a] != args[a]) {
            trace_fail("call %u to %08X: argument %u lifted %08X readable %08X",
                       (uint32_t)k, va, a, c->args[a], args[a]);
            break;
        }
    /* the callee's change to the span, byte by byte, onto what is there now */
    static uint8_t now[TRACE_SPAN_MAX];
    trace_save(now);
    for (uint32_t o = 0; o < s_tr_span; o++)
        if (s_tr_pre[k][o] != s_tr_post[k][o])
            now[o] = s_tr_post[k][o];
    trace_load(now);
    g_eax = c->eax;
    if (c->pushed)
        guest_return_st0(c->st0);
    return g_eax;
}

/* DAH_READABLE_TRACE_LOG=<file>: every traced call, as the lifted routine ran it,
 * for replaying a port of it elsewhere (web/headless: the TypeScript ports are
 * checked against these exactly as trace checks the C). One record:
 *   T <routine> <ecx> <esp> <8 argument dwords> <mismatch 0|1>
 *   G <base> <len> <hex>       each watched range before the call, in order
 *   C <va> <ecx> <8 args> <eax> <pushed> <st0 bits> <off>:<hex>...
 *                              each depth-1 call, its byte changes as runs over
 *                              the packed ranges (offset into the G ranges joined)
 *   P <hex>                    the packed ranges after the lifted routine
 *   Q <hex>                    the 0x40-byte argument area after it
 *   E
 * Written under the trace mutex; the file is opened on first use. */
static FILE *s_tr_log;
static int s_tr_log_tried;

static void hex_out(FILE *f, const uint8_t *b, uint32_t n)
{
    static const char H[] = "0123456789ABCDEF";
    for (uint32_t k = 0; k < n; k++) { fputc(H[b[k] >> 4], f); fputc(H[b[k] & 15], f); }
}

static void trace_log_record(uint32_t va, const Regs *in, const uint8_t *pre,
                             const uint8_t *post, const uint8_t *args_pre,
                             const uint8_t *args_post, int mismatch)
{
    if (!s_tr_log_tried) {
        const char *p = getenv("DAH_READABLE_TRACE_LOG");
        s_tr_log_tried = 1;
        if (p) s_tr_log = fopen(p, "w");
    }
    FILE *f = s_tr_log;
    if (!f || s_tr_overflow) return;
    uint32_t a[8];
    memcpy(a, args_pre, sizeof a);
    fprintf(f, "T %08X %08X %08X", va, in->ecx, in->esp);
    for (int k = 0; k < 8; k++) fprintf(f, " %08X", a[k]);
    fprintf(f, " %d\n", mismatch);
    uint32_t o = 0;
    for (int r = 0; r < s_tr_nr; r++) {
        fprintf(f, "G %08X %X ", s_tr_rb[r], s_tr_rl[r]);
        hex_out(f, pre + o, s_tr_rl[r]);
        fputc('\n', f);
        o += s_tr_rl[r];
    }
    for (int k = 0; k < s_tr_n; k++) {
        const TraceCall *c = &s_tr[k];
        uint64_t st;
        memcpy(&st, &c->st0, 8);
        fprintf(f, "C %08X %08X", c->va, c->ecx);
        for (int j = 0; j < TRACE_ARGS; j++) fprintf(f, " %08X", c->args[j]);
        fprintf(f, " %08X %d %016llX", c->eax, c->pushed, (unsigned long long)st);
        for (uint32_t b = 0; b < s_tr_span;) {
            if (s_tr_pre[k][b] == s_tr_post[k][b]) { b++; continue; }
            uint32_t e = b;
            while (e < s_tr_span && s_tr_pre[k][e] != s_tr_post[k][e]) e++;
            fprintf(f, " %X:", b);
            hex_out(f, s_tr_post[k] + b, e - b);
            b = e;
        }
        fputc('\n', f);
    }
    fprintf(f, "P ");
    hex_out(f, post, s_tr_span);
    fprintf(f, "\nQ ");
    hex_out(f, args_post, 0x40);
    fprintf(f, "\nE\n");
    fflush(f);
}

static void trace_call(int i)
{
    const ReadableRoutine *rt = &k_routines[i];
    static uint8_t pre[TRACE_SPAN_MAX], post_l[TRACE_SPAN_MAX], post_r[TRACE_SPAN_MAX];
    Regs in, a, b;

    if (s_tr_busy || pthread_mutex_trylock(&s_tr_mu) != 0) {
        rt->lifted();                    /* nested in itself, or another thread is in */
        return;
    }
    s_tr_busy = 1;
    regs_save(&in);
    trace_ranges(in.ecx, in.esp);
    trace_save(pre);
    /* the caller's argument area: a routine may use its own argument slots as
     * locals, so the readable run must start from them as they were, and the two
     * results are compared there too, as the declared-range shadow does */
    uint8_t args_pre[0x40], args_l[0x40], args_r[0x40];
    memcpy(args_pre, GUEST(uint8_t, in.esp + 4u), sizeof args_pre);

    s_tr_n = 0; s_tr_overflow = 0;
    s_tr_record = 1; s_tr_depth = 0;
    rt->lifted();
    s_tr_record = 0;
    regs_save(&a);
    trace_save(post_l);
    memcpy(args_l, GUEST(uint8_t, in.esp + 4u), sizeof args_l);

    trace_load(pre);
    memcpy(GUEST(uint8_t, in.esp + 4u), args_pre, sizeof args_pre);
    regs_load(&in);
    s_tr_k = 0; s_tr_bad = 0; s_tr_why[0] = 0;
    g_readable_replay = 1;
    rt->glue();
    g_readable_replay = 0;
    regs_save(&b);
    trace_save(post_r);
    memcpy(args_r, GUEST(uint8_t, in.esp + 4u), sizeof args_r);

    if (s_break[i])                      /* negative control: one byte of the result */
        post_r[0x10] ^= 1;

    char what[200] = "";
    if (s_tr_overflow)
        snprintf(what, sizeof what, "more than %d calls (raise TRACE_MAX_CALLS)", TRACE_MAX_CALLS);
    else if (s_tr_bad)
        snprintf(what, sizeof what, "calls: %s", s_tr_why);
    else if (s_tr_k != s_tr_n)
        snprintf(what, sizeof what, "calls: readable made %d of the lifted routine's %d", s_tr_k, s_tr_n);
    else if (a.esp != b.esp)
        snprintf(what, sizeof what, "esp");
    else if (a.ebx != b.ebx || a.esi != b.esi || a.edi != b.edi || a.ebp != b.ebp)
        snprintf(what, sizeof what, "callee-saved registers");
    else if (rt->ret == RET_INT && a.eax != b.eax)
        snprintf(what, sizeof what, "eax");
    else if (rt->ret == RET_AL && (a.eax & 0xFFu) != (b.eax & 0xFFu))
        snprintf(what, sizeof what, "al");
    else if (rt->ret == RET_ST0 && (a.fp_top != b.fp_top ||
             memcmp(&a.fp[a.fp_top & 7], &b.fp[b.fp_top & 7], sizeof(double))))
        snprintf(what, sizeof what, "ST0");
    else if (memcmp(args_l, args_r, sizeof args_l))
        snprintf(what, sizeof what, "the argument area");
    else
        for (uint32_t o = 0; o < s_tr_span; o++)
            if (post_l[o] != post_r[o]) {
                int r;
                const uint32_t ga = trace_addr(o, &r);
                if (r == s_tr_frame_r)
                    continue;            /* replayed, never compared */
                snprintf(what, sizeof what, "range %d +0x%X (%08X): lifted %02X readable %02X",
                         r, ga - (r >= 0 ? s_tr_rb[r] : 0), ga, post_l[o], post_r[o]);
                break;
            }

    trace_log_record(k_routines[i].va, &in, pre, post_l, args_pre, args_l, what[0] != 0);

    trace_load(post_l);                  /* the game keeps lifted's */
    memcpy(GUEST(uint8_t, in.esp + 4u), args_l, sizeof args_l);
    regs_load(&a);
    s_tr_busy = 0;
    pthread_mutex_unlock(&s_tr_mu);

    pthread_mutex_lock(&s_mu);
    s_stats[i].calls++;
    if (what[0]) {
        s_stats[i].mismatches++;
        if (s_stats[i].logged < 8) {
            s_stats[i].logged++;
            pthread_mutex_unlock(&s_mu);
            fprintf(stderr, "[READABLE] MISMATCH %s (0x%08X) in %s\n", rt->name, rt->va, what);
            fprintf(stderr, "[READABLE]   entry ecx=%08X args=%08X %08X; %d lifted calls:",
                    in.ecx, GUEST_U32(in.esp + 4), GUEST_U32(in.esp + 8), s_tr_n);
            for (int k = 0; k < s_tr_n && k < 16; k++)
                fprintf(stderr, " %08X(%08X)", s_tr[k].va, s_tr[k].args[0]);
            fprintf(stderr, "\n");
            /* DAH_READABLE_TRACE_DUMP=off,off,...: dwords of the first range (from ecx)
             * as they were on entry and after each version */
            const char *dump = getenv("DAH_READABLE_TRACE_DUMP");
            if (dump) {
                char buf[128], *tok, *sv = NULL;
                snprintf(buf, sizeof buf, "%s", dump);
                for (tok = strtok_r(buf, ",", &sv); tok; tok = strtok_r(NULL, ",", &sv)) {
                    uint32_t o = (uint32_t)strtoul(tok, NULL, 0), x, y, z;
                    if (o + 4 > s_tr_rl[0]) continue;
                    memcpy(&x, pre + o, 4); memcpy(&y, post_l + o, 4); memcpy(&z, post_r + o, 4);
                    fprintf(stderr, "[READABLE]     +0x%X: entry %08X lifted %08X readable %08X\n", o, x, y, z);
                }
                fprintf(stderr, "[READABLE]     ranges:");
                for (int r = 0; r < s_tr_nr; r++)
                    fprintf(stderr, " %08X+%X", s_tr_rb[r], s_tr_rl[r]);
                fprintf(stderr, "\n");
            }
            return;
        }
    }
    pthread_mutex_unlock(&s_mu);
    {   /* periodic summary, so a run killed by a timeout still reports */
        static time_t last;
        time_t now = time(NULL);
        if (now - last >= 30) { last = now; print_summary("summary"); }
    }
}

/* A fixed pool of trampolines, one per table slot, so the registry hands out
 * plain guest_fn pointers like any other manual override. Adding a routine is
 * one row in k_routines. Unused slots are never handed out. */
#define TRAMP_POOL 4096
#define TRAMPOLINE(n) \
    static void tramp_##n(void) { \
        if ((n) >= N_ROUTINES) return; \
        if (s_mode == MODE_SHADOW) shadow_call(n); \
        else if (s_mode == MODE_SHADOW_ALL) shadow_call_all(n); \
        else if (s_mode == MODE_TRACE) trace_call(n); \
        else if (s_mode == MODE_CAPTURE) dah_readable_capture_call(n); \
        else { k_routines[n].glue(); s_stats[n].calls++; } \
    }
TRAMPOLINE(0) TRAMPOLINE(1) TRAMPOLINE(2) TRAMPOLINE(3) TRAMPOLINE(4) TRAMPOLINE(5) TRAMPOLINE(6) TRAMPOLINE(7)
TRAMPOLINE(8) TRAMPOLINE(9) TRAMPOLINE(10) TRAMPOLINE(11) TRAMPOLINE(12) TRAMPOLINE(13) TRAMPOLINE(14) TRAMPOLINE(15)
TRAMPOLINE(16) TRAMPOLINE(17) TRAMPOLINE(18) TRAMPOLINE(19) TRAMPOLINE(20) TRAMPOLINE(21) TRAMPOLINE(22) TRAMPOLINE(23)
TRAMPOLINE(24) TRAMPOLINE(25) TRAMPOLINE(26) TRAMPOLINE(27) TRAMPOLINE(28) TRAMPOLINE(29) TRAMPOLINE(30) TRAMPOLINE(31)
TRAMPOLINE(32) TRAMPOLINE(33) TRAMPOLINE(34) TRAMPOLINE(35) TRAMPOLINE(36) TRAMPOLINE(37) TRAMPOLINE(38) TRAMPOLINE(39)
TRAMPOLINE(40) TRAMPOLINE(41) TRAMPOLINE(42) TRAMPOLINE(43) TRAMPOLINE(44) TRAMPOLINE(45) TRAMPOLINE(46) TRAMPOLINE(47)
TRAMPOLINE(48) TRAMPOLINE(49) TRAMPOLINE(50) TRAMPOLINE(51) TRAMPOLINE(52) TRAMPOLINE(53) TRAMPOLINE(54) TRAMPOLINE(55)
TRAMPOLINE(56) TRAMPOLINE(57) TRAMPOLINE(58) TRAMPOLINE(59) TRAMPOLINE(60) TRAMPOLINE(61) TRAMPOLINE(62) TRAMPOLINE(63)
TRAMPOLINE(64) TRAMPOLINE(65) TRAMPOLINE(66) TRAMPOLINE(67) TRAMPOLINE(68) TRAMPOLINE(69) TRAMPOLINE(70) TRAMPOLINE(71)
TRAMPOLINE(72) TRAMPOLINE(73) TRAMPOLINE(74) TRAMPOLINE(75) TRAMPOLINE(76) TRAMPOLINE(77) TRAMPOLINE(78) TRAMPOLINE(79)
TRAMPOLINE(80) TRAMPOLINE(81) TRAMPOLINE(82) TRAMPOLINE(83) TRAMPOLINE(84) TRAMPOLINE(85) TRAMPOLINE(86) TRAMPOLINE(87)
TRAMPOLINE(88) TRAMPOLINE(89) TRAMPOLINE(90) TRAMPOLINE(91) TRAMPOLINE(92) TRAMPOLINE(93) TRAMPOLINE(94) TRAMPOLINE(95)
TRAMPOLINE(96) TRAMPOLINE(97) TRAMPOLINE(98) TRAMPOLINE(99) TRAMPOLINE(100) TRAMPOLINE(101) TRAMPOLINE(102) TRAMPOLINE(103)
TRAMPOLINE(104) TRAMPOLINE(105) TRAMPOLINE(106) TRAMPOLINE(107) TRAMPOLINE(108) TRAMPOLINE(109) TRAMPOLINE(110) TRAMPOLINE(111)
TRAMPOLINE(112) TRAMPOLINE(113) TRAMPOLINE(114) TRAMPOLINE(115) TRAMPOLINE(116) TRAMPOLINE(117) TRAMPOLINE(118) TRAMPOLINE(119)
TRAMPOLINE(120) TRAMPOLINE(121) TRAMPOLINE(122) TRAMPOLINE(123) TRAMPOLINE(124) TRAMPOLINE(125) TRAMPOLINE(126) TRAMPOLINE(127)
TRAMPOLINE(128) TRAMPOLINE(129) TRAMPOLINE(130) TRAMPOLINE(131) TRAMPOLINE(132) TRAMPOLINE(133) TRAMPOLINE(134) TRAMPOLINE(135)
TRAMPOLINE(136) TRAMPOLINE(137) TRAMPOLINE(138) TRAMPOLINE(139) TRAMPOLINE(140) TRAMPOLINE(141) TRAMPOLINE(142) TRAMPOLINE(143)
TRAMPOLINE(144) TRAMPOLINE(145) TRAMPOLINE(146) TRAMPOLINE(147) TRAMPOLINE(148) TRAMPOLINE(149) TRAMPOLINE(150) TRAMPOLINE(151)
TRAMPOLINE(152) TRAMPOLINE(153) TRAMPOLINE(154) TRAMPOLINE(155) TRAMPOLINE(156) TRAMPOLINE(157) TRAMPOLINE(158) TRAMPOLINE(159)
TRAMPOLINE(160) TRAMPOLINE(161) TRAMPOLINE(162) TRAMPOLINE(163) TRAMPOLINE(164) TRAMPOLINE(165) TRAMPOLINE(166) TRAMPOLINE(167)
TRAMPOLINE(168) TRAMPOLINE(169) TRAMPOLINE(170) TRAMPOLINE(171) TRAMPOLINE(172) TRAMPOLINE(173) TRAMPOLINE(174) TRAMPOLINE(175)
TRAMPOLINE(176) TRAMPOLINE(177) TRAMPOLINE(178) TRAMPOLINE(179) TRAMPOLINE(180) TRAMPOLINE(181) TRAMPOLINE(182) TRAMPOLINE(183)
TRAMPOLINE(184) TRAMPOLINE(185) TRAMPOLINE(186) TRAMPOLINE(187) TRAMPOLINE(188) TRAMPOLINE(189) TRAMPOLINE(190) TRAMPOLINE(191)
TRAMPOLINE(192) TRAMPOLINE(193) TRAMPOLINE(194) TRAMPOLINE(195) TRAMPOLINE(196) TRAMPOLINE(197) TRAMPOLINE(198) TRAMPOLINE(199)
TRAMPOLINE(200) TRAMPOLINE(201) TRAMPOLINE(202) TRAMPOLINE(203) TRAMPOLINE(204) TRAMPOLINE(205) TRAMPOLINE(206) TRAMPOLINE(207)
TRAMPOLINE(208) TRAMPOLINE(209) TRAMPOLINE(210) TRAMPOLINE(211) TRAMPOLINE(212) TRAMPOLINE(213) TRAMPOLINE(214) TRAMPOLINE(215)
TRAMPOLINE(216) TRAMPOLINE(217) TRAMPOLINE(218) TRAMPOLINE(219) TRAMPOLINE(220) TRAMPOLINE(221) TRAMPOLINE(222) TRAMPOLINE(223)
TRAMPOLINE(224) TRAMPOLINE(225) TRAMPOLINE(226) TRAMPOLINE(227) TRAMPOLINE(228) TRAMPOLINE(229) TRAMPOLINE(230) TRAMPOLINE(231)
TRAMPOLINE(232) TRAMPOLINE(233) TRAMPOLINE(234) TRAMPOLINE(235) TRAMPOLINE(236) TRAMPOLINE(237) TRAMPOLINE(238) TRAMPOLINE(239)
TRAMPOLINE(240) TRAMPOLINE(241) TRAMPOLINE(242) TRAMPOLINE(243) TRAMPOLINE(244) TRAMPOLINE(245) TRAMPOLINE(246) TRAMPOLINE(247)
TRAMPOLINE(248) TRAMPOLINE(249) TRAMPOLINE(250) TRAMPOLINE(251) TRAMPOLINE(252) TRAMPOLINE(253) TRAMPOLINE(254) TRAMPOLINE(255)
TRAMPOLINE(256) TRAMPOLINE(257) TRAMPOLINE(258) TRAMPOLINE(259) TRAMPOLINE(260) TRAMPOLINE(261) TRAMPOLINE(262) TRAMPOLINE(263)
TRAMPOLINE(264) TRAMPOLINE(265) TRAMPOLINE(266) TRAMPOLINE(267) TRAMPOLINE(268) TRAMPOLINE(269) TRAMPOLINE(270) TRAMPOLINE(271)
TRAMPOLINE(272) TRAMPOLINE(273) TRAMPOLINE(274) TRAMPOLINE(275) TRAMPOLINE(276) TRAMPOLINE(277) TRAMPOLINE(278) TRAMPOLINE(279)
TRAMPOLINE(280) TRAMPOLINE(281) TRAMPOLINE(282) TRAMPOLINE(283) TRAMPOLINE(284) TRAMPOLINE(285) TRAMPOLINE(286) TRAMPOLINE(287)
TRAMPOLINE(288) TRAMPOLINE(289) TRAMPOLINE(290) TRAMPOLINE(291) TRAMPOLINE(292) TRAMPOLINE(293) TRAMPOLINE(294) TRAMPOLINE(295)
TRAMPOLINE(296) TRAMPOLINE(297) TRAMPOLINE(298) TRAMPOLINE(299) TRAMPOLINE(300) TRAMPOLINE(301) TRAMPOLINE(302) TRAMPOLINE(303)
TRAMPOLINE(304) TRAMPOLINE(305) TRAMPOLINE(306) TRAMPOLINE(307) TRAMPOLINE(308) TRAMPOLINE(309) TRAMPOLINE(310) TRAMPOLINE(311)
TRAMPOLINE(312) TRAMPOLINE(313) TRAMPOLINE(314) TRAMPOLINE(315) TRAMPOLINE(316) TRAMPOLINE(317) TRAMPOLINE(318) TRAMPOLINE(319)
TRAMPOLINE(320) TRAMPOLINE(321) TRAMPOLINE(322) TRAMPOLINE(323) TRAMPOLINE(324) TRAMPOLINE(325) TRAMPOLINE(326) TRAMPOLINE(327)
TRAMPOLINE(328) TRAMPOLINE(329) TRAMPOLINE(330) TRAMPOLINE(331) TRAMPOLINE(332) TRAMPOLINE(333) TRAMPOLINE(334) TRAMPOLINE(335)
TRAMPOLINE(336) TRAMPOLINE(337) TRAMPOLINE(338) TRAMPOLINE(339) TRAMPOLINE(340) TRAMPOLINE(341) TRAMPOLINE(342) TRAMPOLINE(343)
TRAMPOLINE(344) TRAMPOLINE(345) TRAMPOLINE(346) TRAMPOLINE(347) TRAMPOLINE(348) TRAMPOLINE(349) TRAMPOLINE(350) TRAMPOLINE(351)
TRAMPOLINE(352) TRAMPOLINE(353) TRAMPOLINE(354) TRAMPOLINE(355) TRAMPOLINE(356) TRAMPOLINE(357) TRAMPOLINE(358) TRAMPOLINE(359)
TRAMPOLINE(360) TRAMPOLINE(361) TRAMPOLINE(362) TRAMPOLINE(363) TRAMPOLINE(364) TRAMPOLINE(365) TRAMPOLINE(366) TRAMPOLINE(367)
TRAMPOLINE(368) TRAMPOLINE(369) TRAMPOLINE(370) TRAMPOLINE(371) TRAMPOLINE(372) TRAMPOLINE(373) TRAMPOLINE(374) TRAMPOLINE(375)
TRAMPOLINE(376) TRAMPOLINE(377) TRAMPOLINE(378) TRAMPOLINE(379) TRAMPOLINE(380) TRAMPOLINE(381) TRAMPOLINE(382) TRAMPOLINE(383)
TRAMPOLINE(384) TRAMPOLINE(385) TRAMPOLINE(386) TRAMPOLINE(387) TRAMPOLINE(388) TRAMPOLINE(389) TRAMPOLINE(390) TRAMPOLINE(391)
TRAMPOLINE(392) TRAMPOLINE(393) TRAMPOLINE(394) TRAMPOLINE(395) TRAMPOLINE(396) TRAMPOLINE(397) TRAMPOLINE(398) TRAMPOLINE(399)
TRAMPOLINE(400) TRAMPOLINE(401) TRAMPOLINE(402) TRAMPOLINE(403) TRAMPOLINE(404) TRAMPOLINE(405) TRAMPOLINE(406) TRAMPOLINE(407)
TRAMPOLINE(408) TRAMPOLINE(409) TRAMPOLINE(410) TRAMPOLINE(411) TRAMPOLINE(412) TRAMPOLINE(413) TRAMPOLINE(414) TRAMPOLINE(415)
TRAMPOLINE(416) TRAMPOLINE(417) TRAMPOLINE(418) TRAMPOLINE(419) TRAMPOLINE(420) TRAMPOLINE(421) TRAMPOLINE(422) TRAMPOLINE(423)
TRAMPOLINE(424) TRAMPOLINE(425) TRAMPOLINE(426) TRAMPOLINE(427) TRAMPOLINE(428) TRAMPOLINE(429) TRAMPOLINE(430) TRAMPOLINE(431)
TRAMPOLINE(432) TRAMPOLINE(433) TRAMPOLINE(434) TRAMPOLINE(435) TRAMPOLINE(436) TRAMPOLINE(437) TRAMPOLINE(438) TRAMPOLINE(439)
TRAMPOLINE(440) TRAMPOLINE(441) TRAMPOLINE(442) TRAMPOLINE(443) TRAMPOLINE(444) TRAMPOLINE(445) TRAMPOLINE(446) TRAMPOLINE(447)
TRAMPOLINE(448) TRAMPOLINE(449) TRAMPOLINE(450) TRAMPOLINE(451) TRAMPOLINE(452) TRAMPOLINE(453) TRAMPOLINE(454) TRAMPOLINE(455)
TRAMPOLINE(456) TRAMPOLINE(457) TRAMPOLINE(458) TRAMPOLINE(459) TRAMPOLINE(460) TRAMPOLINE(461) TRAMPOLINE(462) TRAMPOLINE(463)
TRAMPOLINE(464) TRAMPOLINE(465) TRAMPOLINE(466) TRAMPOLINE(467) TRAMPOLINE(468) TRAMPOLINE(469) TRAMPOLINE(470) TRAMPOLINE(471)
TRAMPOLINE(472) TRAMPOLINE(473) TRAMPOLINE(474) TRAMPOLINE(475) TRAMPOLINE(476) TRAMPOLINE(477) TRAMPOLINE(478) TRAMPOLINE(479)
TRAMPOLINE(480) TRAMPOLINE(481) TRAMPOLINE(482) TRAMPOLINE(483) TRAMPOLINE(484) TRAMPOLINE(485) TRAMPOLINE(486) TRAMPOLINE(487)
TRAMPOLINE(488) TRAMPOLINE(489) TRAMPOLINE(490) TRAMPOLINE(491) TRAMPOLINE(492) TRAMPOLINE(493) TRAMPOLINE(494) TRAMPOLINE(495)
TRAMPOLINE(496) TRAMPOLINE(497) TRAMPOLINE(498) TRAMPOLINE(499) TRAMPOLINE(500) TRAMPOLINE(501) TRAMPOLINE(502) TRAMPOLINE(503)
TRAMPOLINE(504) TRAMPOLINE(505) TRAMPOLINE(506) TRAMPOLINE(507) TRAMPOLINE(508) TRAMPOLINE(509) TRAMPOLINE(510) TRAMPOLINE(511)
TRAMPOLINE(512) TRAMPOLINE(513) TRAMPOLINE(514) TRAMPOLINE(515) TRAMPOLINE(516) TRAMPOLINE(517) TRAMPOLINE(518) TRAMPOLINE(519)
TRAMPOLINE(520) TRAMPOLINE(521) TRAMPOLINE(522) TRAMPOLINE(523) TRAMPOLINE(524) TRAMPOLINE(525) TRAMPOLINE(526) TRAMPOLINE(527)
TRAMPOLINE(528) TRAMPOLINE(529) TRAMPOLINE(530) TRAMPOLINE(531) TRAMPOLINE(532) TRAMPOLINE(533) TRAMPOLINE(534) TRAMPOLINE(535)
TRAMPOLINE(536) TRAMPOLINE(537) TRAMPOLINE(538) TRAMPOLINE(539) TRAMPOLINE(540) TRAMPOLINE(541) TRAMPOLINE(542) TRAMPOLINE(543)
TRAMPOLINE(544) TRAMPOLINE(545) TRAMPOLINE(546) TRAMPOLINE(547) TRAMPOLINE(548) TRAMPOLINE(549) TRAMPOLINE(550) TRAMPOLINE(551)
TRAMPOLINE(552) TRAMPOLINE(553) TRAMPOLINE(554) TRAMPOLINE(555) TRAMPOLINE(556) TRAMPOLINE(557) TRAMPOLINE(558) TRAMPOLINE(559)
TRAMPOLINE(560) TRAMPOLINE(561) TRAMPOLINE(562) TRAMPOLINE(563) TRAMPOLINE(564) TRAMPOLINE(565) TRAMPOLINE(566) TRAMPOLINE(567)
TRAMPOLINE(568) TRAMPOLINE(569) TRAMPOLINE(570) TRAMPOLINE(571) TRAMPOLINE(572) TRAMPOLINE(573) TRAMPOLINE(574) TRAMPOLINE(575)
TRAMPOLINE(576) TRAMPOLINE(577) TRAMPOLINE(578) TRAMPOLINE(579) TRAMPOLINE(580) TRAMPOLINE(581) TRAMPOLINE(582) TRAMPOLINE(583)
TRAMPOLINE(584) TRAMPOLINE(585) TRAMPOLINE(586) TRAMPOLINE(587) TRAMPOLINE(588) TRAMPOLINE(589) TRAMPOLINE(590) TRAMPOLINE(591)
TRAMPOLINE(592) TRAMPOLINE(593) TRAMPOLINE(594) TRAMPOLINE(595) TRAMPOLINE(596) TRAMPOLINE(597) TRAMPOLINE(598) TRAMPOLINE(599)
TRAMPOLINE(600) TRAMPOLINE(601) TRAMPOLINE(602) TRAMPOLINE(603) TRAMPOLINE(604) TRAMPOLINE(605) TRAMPOLINE(606) TRAMPOLINE(607)
TRAMPOLINE(608) TRAMPOLINE(609) TRAMPOLINE(610) TRAMPOLINE(611) TRAMPOLINE(612) TRAMPOLINE(613) TRAMPOLINE(614) TRAMPOLINE(615)
TRAMPOLINE(616) TRAMPOLINE(617) TRAMPOLINE(618) TRAMPOLINE(619) TRAMPOLINE(620) TRAMPOLINE(621) TRAMPOLINE(622) TRAMPOLINE(623)
TRAMPOLINE(624) TRAMPOLINE(625) TRAMPOLINE(626) TRAMPOLINE(627) TRAMPOLINE(628) TRAMPOLINE(629) TRAMPOLINE(630) TRAMPOLINE(631)
TRAMPOLINE(632) TRAMPOLINE(633) TRAMPOLINE(634) TRAMPOLINE(635) TRAMPOLINE(636) TRAMPOLINE(637) TRAMPOLINE(638) TRAMPOLINE(639)
TRAMPOLINE(640) TRAMPOLINE(641) TRAMPOLINE(642) TRAMPOLINE(643) TRAMPOLINE(644) TRAMPOLINE(645) TRAMPOLINE(646) TRAMPOLINE(647)
TRAMPOLINE(648) TRAMPOLINE(649) TRAMPOLINE(650) TRAMPOLINE(651) TRAMPOLINE(652) TRAMPOLINE(653) TRAMPOLINE(654) TRAMPOLINE(655)
TRAMPOLINE(656) TRAMPOLINE(657) TRAMPOLINE(658) TRAMPOLINE(659) TRAMPOLINE(660) TRAMPOLINE(661) TRAMPOLINE(662) TRAMPOLINE(663)
TRAMPOLINE(664) TRAMPOLINE(665) TRAMPOLINE(666) TRAMPOLINE(667) TRAMPOLINE(668) TRAMPOLINE(669) TRAMPOLINE(670) TRAMPOLINE(671)
TRAMPOLINE(672) TRAMPOLINE(673) TRAMPOLINE(674) TRAMPOLINE(675) TRAMPOLINE(676) TRAMPOLINE(677) TRAMPOLINE(678) TRAMPOLINE(679)
TRAMPOLINE(680) TRAMPOLINE(681) TRAMPOLINE(682) TRAMPOLINE(683) TRAMPOLINE(684) TRAMPOLINE(685) TRAMPOLINE(686) TRAMPOLINE(687)
TRAMPOLINE(688) TRAMPOLINE(689) TRAMPOLINE(690) TRAMPOLINE(691) TRAMPOLINE(692) TRAMPOLINE(693) TRAMPOLINE(694) TRAMPOLINE(695)
TRAMPOLINE(696) TRAMPOLINE(697) TRAMPOLINE(698) TRAMPOLINE(699) TRAMPOLINE(700) TRAMPOLINE(701) TRAMPOLINE(702) TRAMPOLINE(703)
TRAMPOLINE(704) TRAMPOLINE(705) TRAMPOLINE(706) TRAMPOLINE(707) TRAMPOLINE(708) TRAMPOLINE(709) TRAMPOLINE(710) TRAMPOLINE(711)
TRAMPOLINE(712) TRAMPOLINE(713) TRAMPOLINE(714) TRAMPOLINE(715) TRAMPOLINE(716) TRAMPOLINE(717) TRAMPOLINE(718) TRAMPOLINE(719)
TRAMPOLINE(720) TRAMPOLINE(721) TRAMPOLINE(722) TRAMPOLINE(723) TRAMPOLINE(724) TRAMPOLINE(725) TRAMPOLINE(726) TRAMPOLINE(727)
TRAMPOLINE(728) TRAMPOLINE(729) TRAMPOLINE(730) TRAMPOLINE(731) TRAMPOLINE(732) TRAMPOLINE(733) TRAMPOLINE(734) TRAMPOLINE(735)
TRAMPOLINE(736) TRAMPOLINE(737) TRAMPOLINE(738) TRAMPOLINE(739) TRAMPOLINE(740) TRAMPOLINE(741) TRAMPOLINE(742) TRAMPOLINE(743)
TRAMPOLINE(744) TRAMPOLINE(745) TRAMPOLINE(746) TRAMPOLINE(747) TRAMPOLINE(748) TRAMPOLINE(749) TRAMPOLINE(750) TRAMPOLINE(751)
TRAMPOLINE(752) TRAMPOLINE(753) TRAMPOLINE(754) TRAMPOLINE(755) TRAMPOLINE(756) TRAMPOLINE(757) TRAMPOLINE(758) TRAMPOLINE(759)
TRAMPOLINE(760) TRAMPOLINE(761) TRAMPOLINE(762) TRAMPOLINE(763) TRAMPOLINE(764) TRAMPOLINE(765) TRAMPOLINE(766) TRAMPOLINE(767)
TRAMPOLINE(768) TRAMPOLINE(769) TRAMPOLINE(770) TRAMPOLINE(771) TRAMPOLINE(772) TRAMPOLINE(773) TRAMPOLINE(774) TRAMPOLINE(775)
TRAMPOLINE(776) TRAMPOLINE(777) TRAMPOLINE(778) TRAMPOLINE(779) TRAMPOLINE(780) TRAMPOLINE(781) TRAMPOLINE(782) TRAMPOLINE(783)
TRAMPOLINE(784) TRAMPOLINE(785) TRAMPOLINE(786) TRAMPOLINE(787) TRAMPOLINE(788) TRAMPOLINE(789) TRAMPOLINE(790) TRAMPOLINE(791)
TRAMPOLINE(792) TRAMPOLINE(793) TRAMPOLINE(794) TRAMPOLINE(795) TRAMPOLINE(796) TRAMPOLINE(797) TRAMPOLINE(798) TRAMPOLINE(799)
TRAMPOLINE(800) TRAMPOLINE(801) TRAMPOLINE(802) TRAMPOLINE(803) TRAMPOLINE(804) TRAMPOLINE(805) TRAMPOLINE(806) TRAMPOLINE(807)
TRAMPOLINE(808) TRAMPOLINE(809) TRAMPOLINE(810) TRAMPOLINE(811) TRAMPOLINE(812) TRAMPOLINE(813) TRAMPOLINE(814) TRAMPOLINE(815)
TRAMPOLINE(816) TRAMPOLINE(817) TRAMPOLINE(818) TRAMPOLINE(819) TRAMPOLINE(820) TRAMPOLINE(821) TRAMPOLINE(822) TRAMPOLINE(823)
TRAMPOLINE(824) TRAMPOLINE(825) TRAMPOLINE(826) TRAMPOLINE(827) TRAMPOLINE(828) TRAMPOLINE(829) TRAMPOLINE(830) TRAMPOLINE(831)
TRAMPOLINE(832) TRAMPOLINE(833) TRAMPOLINE(834) TRAMPOLINE(835) TRAMPOLINE(836) TRAMPOLINE(837) TRAMPOLINE(838) TRAMPOLINE(839)
TRAMPOLINE(840) TRAMPOLINE(841) TRAMPOLINE(842) TRAMPOLINE(843) TRAMPOLINE(844) TRAMPOLINE(845) TRAMPOLINE(846) TRAMPOLINE(847)
TRAMPOLINE(848) TRAMPOLINE(849) TRAMPOLINE(850) TRAMPOLINE(851) TRAMPOLINE(852) TRAMPOLINE(853) TRAMPOLINE(854) TRAMPOLINE(855)
TRAMPOLINE(856) TRAMPOLINE(857) TRAMPOLINE(858) TRAMPOLINE(859) TRAMPOLINE(860) TRAMPOLINE(861) TRAMPOLINE(862) TRAMPOLINE(863)
TRAMPOLINE(864) TRAMPOLINE(865) TRAMPOLINE(866) TRAMPOLINE(867) TRAMPOLINE(868) TRAMPOLINE(869) TRAMPOLINE(870) TRAMPOLINE(871)
TRAMPOLINE(872) TRAMPOLINE(873) TRAMPOLINE(874) TRAMPOLINE(875) TRAMPOLINE(876) TRAMPOLINE(877) TRAMPOLINE(878) TRAMPOLINE(879)
TRAMPOLINE(880) TRAMPOLINE(881) TRAMPOLINE(882) TRAMPOLINE(883) TRAMPOLINE(884) TRAMPOLINE(885) TRAMPOLINE(886) TRAMPOLINE(887)
TRAMPOLINE(888) TRAMPOLINE(889) TRAMPOLINE(890) TRAMPOLINE(891) TRAMPOLINE(892) TRAMPOLINE(893) TRAMPOLINE(894) TRAMPOLINE(895)
TRAMPOLINE(896) TRAMPOLINE(897) TRAMPOLINE(898) TRAMPOLINE(899) TRAMPOLINE(900) TRAMPOLINE(901) TRAMPOLINE(902) TRAMPOLINE(903)
TRAMPOLINE(904) TRAMPOLINE(905) TRAMPOLINE(906) TRAMPOLINE(907) TRAMPOLINE(908) TRAMPOLINE(909) TRAMPOLINE(910) TRAMPOLINE(911)
TRAMPOLINE(912) TRAMPOLINE(913) TRAMPOLINE(914) TRAMPOLINE(915) TRAMPOLINE(916) TRAMPOLINE(917) TRAMPOLINE(918) TRAMPOLINE(919)
TRAMPOLINE(920) TRAMPOLINE(921) TRAMPOLINE(922) TRAMPOLINE(923) TRAMPOLINE(924) TRAMPOLINE(925) TRAMPOLINE(926) TRAMPOLINE(927)
TRAMPOLINE(928) TRAMPOLINE(929) TRAMPOLINE(930) TRAMPOLINE(931) TRAMPOLINE(932) TRAMPOLINE(933) TRAMPOLINE(934) TRAMPOLINE(935)
TRAMPOLINE(936) TRAMPOLINE(937) TRAMPOLINE(938) TRAMPOLINE(939) TRAMPOLINE(940) TRAMPOLINE(941) TRAMPOLINE(942) TRAMPOLINE(943)
TRAMPOLINE(944) TRAMPOLINE(945) TRAMPOLINE(946) TRAMPOLINE(947) TRAMPOLINE(948) TRAMPOLINE(949) TRAMPOLINE(950) TRAMPOLINE(951)
TRAMPOLINE(952) TRAMPOLINE(953) TRAMPOLINE(954) TRAMPOLINE(955) TRAMPOLINE(956) TRAMPOLINE(957) TRAMPOLINE(958) TRAMPOLINE(959)
TRAMPOLINE(960) TRAMPOLINE(961) TRAMPOLINE(962) TRAMPOLINE(963) TRAMPOLINE(964) TRAMPOLINE(965) TRAMPOLINE(966) TRAMPOLINE(967)
TRAMPOLINE(968) TRAMPOLINE(969) TRAMPOLINE(970) TRAMPOLINE(971) TRAMPOLINE(972) TRAMPOLINE(973) TRAMPOLINE(974) TRAMPOLINE(975)
TRAMPOLINE(976) TRAMPOLINE(977) TRAMPOLINE(978) TRAMPOLINE(979) TRAMPOLINE(980) TRAMPOLINE(981) TRAMPOLINE(982) TRAMPOLINE(983)
TRAMPOLINE(984) TRAMPOLINE(985) TRAMPOLINE(986) TRAMPOLINE(987) TRAMPOLINE(988) TRAMPOLINE(989) TRAMPOLINE(990) TRAMPOLINE(991)
TRAMPOLINE(992) TRAMPOLINE(993) TRAMPOLINE(994) TRAMPOLINE(995) TRAMPOLINE(996) TRAMPOLINE(997) TRAMPOLINE(998) TRAMPOLINE(999)
TRAMPOLINE(1000) TRAMPOLINE(1001) TRAMPOLINE(1002) TRAMPOLINE(1003) TRAMPOLINE(1004) TRAMPOLINE(1005) TRAMPOLINE(1006) TRAMPOLINE(1007)
TRAMPOLINE(1008) TRAMPOLINE(1009) TRAMPOLINE(1010) TRAMPOLINE(1011) TRAMPOLINE(1012) TRAMPOLINE(1013) TRAMPOLINE(1014) TRAMPOLINE(1015)
TRAMPOLINE(1016) TRAMPOLINE(1017) TRAMPOLINE(1018) TRAMPOLINE(1019) TRAMPOLINE(1020) TRAMPOLINE(1021) TRAMPOLINE(1022) TRAMPOLINE(1023)
TRAMPOLINE(1024) TRAMPOLINE(1025) TRAMPOLINE(1026) TRAMPOLINE(1027) TRAMPOLINE(1028) TRAMPOLINE(1029) TRAMPOLINE(1030) TRAMPOLINE(1031)
TRAMPOLINE(1032) TRAMPOLINE(1033) TRAMPOLINE(1034) TRAMPOLINE(1035) TRAMPOLINE(1036) TRAMPOLINE(1037) TRAMPOLINE(1038) TRAMPOLINE(1039)
TRAMPOLINE(1040) TRAMPOLINE(1041) TRAMPOLINE(1042) TRAMPOLINE(1043) TRAMPOLINE(1044) TRAMPOLINE(1045) TRAMPOLINE(1046) TRAMPOLINE(1047)
TRAMPOLINE(1048) TRAMPOLINE(1049) TRAMPOLINE(1050) TRAMPOLINE(1051) TRAMPOLINE(1052) TRAMPOLINE(1053) TRAMPOLINE(1054) TRAMPOLINE(1055)
TRAMPOLINE(1056) TRAMPOLINE(1057) TRAMPOLINE(1058) TRAMPOLINE(1059) TRAMPOLINE(1060) TRAMPOLINE(1061) TRAMPOLINE(1062) TRAMPOLINE(1063)
TRAMPOLINE(1064) TRAMPOLINE(1065) TRAMPOLINE(1066) TRAMPOLINE(1067) TRAMPOLINE(1068) TRAMPOLINE(1069) TRAMPOLINE(1070) TRAMPOLINE(1071)
TRAMPOLINE(1072) TRAMPOLINE(1073) TRAMPOLINE(1074) TRAMPOLINE(1075) TRAMPOLINE(1076) TRAMPOLINE(1077) TRAMPOLINE(1078) TRAMPOLINE(1079)
TRAMPOLINE(1080) TRAMPOLINE(1081) TRAMPOLINE(1082) TRAMPOLINE(1083) TRAMPOLINE(1084) TRAMPOLINE(1085) TRAMPOLINE(1086) TRAMPOLINE(1087)
TRAMPOLINE(1088) TRAMPOLINE(1089) TRAMPOLINE(1090) TRAMPOLINE(1091) TRAMPOLINE(1092) TRAMPOLINE(1093) TRAMPOLINE(1094) TRAMPOLINE(1095)
TRAMPOLINE(1096) TRAMPOLINE(1097) TRAMPOLINE(1098) TRAMPOLINE(1099) TRAMPOLINE(1100) TRAMPOLINE(1101) TRAMPOLINE(1102) TRAMPOLINE(1103)
TRAMPOLINE(1104) TRAMPOLINE(1105) TRAMPOLINE(1106) TRAMPOLINE(1107) TRAMPOLINE(1108) TRAMPOLINE(1109) TRAMPOLINE(1110) TRAMPOLINE(1111)
TRAMPOLINE(1112) TRAMPOLINE(1113) TRAMPOLINE(1114) TRAMPOLINE(1115) TRAMPOLINE(1116) TRAMPOLINE(1117) TRAMPOLINE(1118) TRAMPOLINE(1119)
TRAMPOLINE(1120) TRAMPOLINE(1121) TRAMPOLINE(1122) TRAMPOLINE(1123) TRAMPOLINE(1124) TRAMPOLINE(1125) TRAMPOLINE(1126) TRAMPOLINE(1127)
TRAMPOLINE(1128) TRAMPOLINE(1129) TRAMPOLINE(1130) TRAMPOLINE(1131) TRAMPOLINE(1132) TRAMPOLINE(1133) TRAMPOLINE(1134) TRAMPOLINE(1135)
TRAMPOLINE(1136) TRAMPOLINE(1137) TRAMPOLINE(1138) TRAMPOLINE(1139) TRAMPOLINE(1140) TRAMPOLINE(1141) TRAMPOLINE(1142) TRAMPOLINE(1143)
TRAMPOLINE(1144) TRAMPOLINE(1145) TRAMPOLINE(1146) TRAMPOLINE(1147) TRAMPOLINE(1148) TRAMPOLINE(1149) TRAMPOLINE(1150) TRAMPOLINE(1151)
TRAMPOLINE(1152) TRAMPOLINE(1153) TRAMPOLINE(1154) TRAMPOLINE(1155) TRAMPOLINE(1156) TRAMPOLINE(1157) TRAMPOLINE(1158) TRAMPOLINE(1159)
TRAMPOLINE(1160) TRAMPOLINE(1161) TRAMPOLINE(1162) TRAMPOLINE(1163) TRAMPOLINE(1164) TRAMPOLINE(1165) TRAMPOLINE(1166) TRAMPOLINE(1167)
TRAMPOLINE(1168) TRAMPOLINE(1169) TRAMPOLINE(1170) TRAMPOLINE(1171) TRAMPOLINE(1172) TRAMPOLINE(1173) TRAMPOLINE(1174) TRAMPOLINE(1175)
TRAMPOLINE(1176) TRAMPOLINE(1177) TRAMPOLINE(1178) TRAMPOLINE(1179) TRAMPOLINE(1180) TRAMPOLINE(1181) TRAMPOLINE(1182) TRAMPOLINE(1183)
TRAMPOLINE(1184) TRAMPOLINE(1185) TRAMPOLINE(1186) TRAMPOLINE(1187) TRAMPOLINE(1188) TRAMPOLINE(1189) TRAMPOLINE(1190) TRAMPOLINE(1191)
TRAMPOLINE(1192) TRAMPOLINE(1193) TRAMPOLINE(1194) TRAMPOLINE(1195) TRAMPOLINE(1196) TRAMPOLINE(1197) TRAMPOLINE(1198) TRAMPOLINE(1199)
TRAMPOLINE(1200) TRAMPOLINE(1201) TRAMPOLINE(1202) TRAMPOLINE(1203) TRAMPOLINE(1204) TRAMPOLINE(1205) TRAMPOLINE(1206) TRAMPOLINE(1207)
TRAMPOLINE(1208) TRAMPOLINE(1209) TRAMPOLINE(1210) TRAMPOLINE(1211) TRAMPOLINE(1212) TRAMPOLINE(1213) TRAMPOLINE(1214) TRAMPOLINE(1215)
TRAMPOLINE(1216) TRAMPOLINE(1217) TRAMPOLINE(1218) TRAMPOLINE(1219) TRAMPOLINE(1220) TRAMPOLINE(1221) TRAMPOLINE(1222) TRAMPOLINE(1223)
TRAMPOLINE(1224) TRAMPOLINE(1225) TRAMPOLINE(1226) TRAMPOLINE(1227) TRAMPOLINE(1228) TRAMPOLINE(1229) TRAMPOLINE(1230) TRAMPOLINE(1231)
TRAMPOLINE(1232) TRAMPOLINE(1233) TRAMPOLINE(1234) TRAMPOLINE(1235) TRAMPOLINE(1236) TRAMPOLINE(1237) TRAMPOLINE(1238) TRAMPOLINE(1239)
TRAMPOLINE(1240) TRAMPOLINE(1241) TRAMPOLINE(1242) TRAMPOLINE(1243) TRAMPOLINE(1244) TRAMPOLINE(1245) TRAMPOLINE(1246) TRAMPOLINE(1247)
TRAMPOLINE(1248) TRAMPOLINE(1249) TRAMPOLINE(1250) TRAMPOLINE(1251) TRAMPOLINE(1252) TRAMPOLINE(1253) TRAMPOLINE(1254) TRAMPOLINE(1255)
TRAMPOLINE(1256) TRAMPOLINE(1257) TRAMPOLINE(1258) TRAMPOLINE(1259) TRAMPOLINE(1260) TRAMPOLINE(1261) TRAMPOLINE(1262) TRAMPOLINE(1263)
TRAMPOLINE(1264) TRAMPOLINE(1265) TRAMPOLINE(1266) TRAMPOLINE(1267) TRAMPOLINE(1268) TRAMPOLINE(1269) TRAMPOLINE(1270) TRAMPOLINE(1271)
TRAMPOLINE(1272) TRAMPOLINE(1273) TRAMPOLINE(1274) TRAMPOLINE(1275) TRAMPOLINE(1276) TRAMPOLINE(1277) TRAMPOLINE(1278) TRAMPOLINE(1279)
TRAMPOLINE(1280) TRAMPOLINE(1281) TRAMPOLINE(1282) TRAMPOLINE(1283) TRAMPOLINE(1284) TRAMPOLINE(1285) TRAMPOLINE(1286) TRAMPOLINE(1287)
TRAMPOLINE(1288) TRAMPOLINE(1289) TRAMPOLINE(1290) TRAMPOLINE(1291) TRAMPOLINE(1292) TRAMPOLINE(1293) TRAMPOLINE(1294) TRAMPOLINE(1295)
TRAMPOLINE(1296) TRAMPOLINE(1297) TRAMPOLINE(1298) TRAMPOLINE(1299) TRAMPOLINE(1300) TRAMPOLINE(1301) TRAMPOLINE(1302) TRAMPOLINE(1303)
TRAMPOLINE(1304) TRAMPOLINE(1305) TRAMPOLINE(1306) TRAMPOLINE(1307) TRAMPOLINE(1308) TRAMPOLINE(1309) TRAMPOLINE(1310) TRAMPOLINE(1311)
TRAMPOLINE(1312) TRAMPOLINE(1313) TRAMPOLINE(1314) TRAMPOLINE(1315) TRAMPOLINE(1316) TRAMPOLINE(1317) TRAMPOLINE(1318) TRAMPOLINE(1319)
TRAMPOLINE(1320) TRAMPOLINE(1321) TRAMPOLINE(1322) TRAMPOLINE(1323) TRAMPOLINE(1324) TRAMPOLINE(1325) TRAMPOLINE(1326) TRAMPOLINE(1327)
TRAMPOLINE(1328) TRAMPOLINE(1329) TRAMPOLINE(1330) TRAMPOLINE(1331) TRAMPOLINE(1332) TRAMPOLINE(1333) TRAMPOLINE(1334) TRAMPOLINE(1335)
TRAMPOLINE(1336) TRAMPOLINE(1337) TRAMPOLINE(1338) TRAMPOLINE(1339) TRAMPOLINE(1340) TRAMPOLINE(1341) TRAMPOLINE(1342) TRAMPOLINE(1343)
TRAMPOLINE(1344) TRAMPOLINE(1345) TRAMPOLINE(1346) TRAMPOLINE(1347) TRAMPOLINE(1348) TRAMPOLINE(1349) TRAMPOLINE(1350) TRAMPOLINE(1351)
TRAMPOLINE(1352) TRAMPOLINE(1353) TRAMPOLINE(1354) TRAMPOLINE(1355) TRAMPOLINE(1356) TRAMPOLINE(1357) TRAMPOLINE(1358) TRAMPOLINE(1359)
TRAMPOLINE(1360) TRAMPOLINE(1361) TRAMPOLINE(1362) TRAMPOLINE(1363) TRAMPOLINE(1364) TRAMPOLINE(1365) TRAMPOLINE(1366) TRAMPOLINE(1367)
TRAMPOLINE(1368) TRAMPOLINE(1369) TRAMPOLINE(1370) TRAMPOLINE(1371) TRAMPOLINE(1372) TRAMPOLINE(1373) TRAMPOLINE(1374) TRAMPOLINE(1375)
TRAMPOLINE(1376) TRAMPOLINE(1377) TRAMPOLINE(1378) TRAMPOLINE(1379) TRAMPOLINE(1380) TRAMPOLINE(1381) TRAMPOLINE(1382) TRAMPOLINE(1383)
TRAMPOLINE(1384) TRAMPOLINE(1385) TRAMPOLINE(1386) TRAMPOLINE(1387) TRAMPOLINE(1388) TRAMPOLINE(1389) TRAMPOLINE(1390) TRAMPOLINE(1391)
TRAMPOLINE(1392) TRAMPOLINE(1393) TRAMPOLINE(1394) TRAMPOLINE(1395) TRAMPOLINE(1396) TRAMPOLINE(1397) TRAMPOLINE(1398) TRAMPOLINE(1399)
TRAMPOLINE(1400) TRAMPOLINE(1401) TRAMPOLINE(1402) TRAMPOLINE(1403) TRAMPOLINE(1404) TRAMPOLINE(1405) TRAMPOLINE(1406) TRAMPOLINE(1407)
TRAMPOLINE(1408) TRAMPOLINE(1409) TRAMPOLINE(1410) TRAMPOLINE(1411) TRAMPOLINE(1412) TRAMPOLINE(1413) TRAMPOLINE(1414) TRAMPOLINE(1415)
TRAMPOLINE(1416) TRAMPOLINE(1417) TRAMPOLINE(1418) TRAMPOLINE(1419) TRAMPOLINE(1420) TRAMPOLINE(1421) TRAMPOLINE(1422) TRAMPOLINE(1423)
TRAMPOLINE(1424) TRAMPOLINE(1425) TRAMPOLINE(1426) TRAMPOLINE(1427) TRAMPOLINE(1428) TRAMPOLINE(1429) TRAMPOLINE(1430) TRAMPOLINE(1431)
TRAMPOLINE(1432) TRAMPOLINE(1433) TRAMPOLINE(1434) TRAMPOLINE(1435) TRAMPOLINE(1436) TRAMPOLINE(1437) TRAMPOLINE(1438) TRAMPOLINE(1439)
TRAMPOLINE(1440) TRAMPOLINE(1441) TRAMPOLINE(1442) TRAMPOLINE(1443) TRAMPOLINE(1444) TRAMPOLINE(1445) TRAMPOLINE(1446) TRAMPOLINE(1447)
TRAMPOLINE(1448) TRAMPOLINE(1449) TRAMPOLINE(1450) TRAMPOLINE(1451) TRAMPOLINE(1452) TRAMPOLINE(1453) TRAMPOLINE(1454) TRAMPOLINE(1455)
TRAMPOLINE(1456) TRAMPOLINE(1457) TRAMPOLINE(1458) TRAMPOLINE(1459) TRAMPOLINE(1460) TRAMPOLINE(1461) TRAMPOLINE(1462) TRAMPOLINE(1463)
TRAMPOLINE(1464) TRAMPOLINE(1465) TRAMPOLINE(1466) TRAMPOLINE(1467) TRAMPOLINE(1468) TRAMPOLINE(1469) TRAMPOLINE(1470) TRAMPOLINE(1471)
TRAMPOLINE(1472) TRAMPOLINE(1473) TRAMPOLINE(1474) TRAMPOLINE(1475) TRAMPOLINE(1476) TRAMPOLINE(1477) TRAMPOLINE(1478) TRAMPOLINE(1479)
TRAMPOLINE(1480) TRAMPOLINE(1481) TRAMPOLINE(1482) TRAMPOLINE(1483) TRAMPOLINE(1484) TRAMPOLINE(1485) TRAMPOLINE(1486) TRAMPOLINE(1487)
TRAMPOLINE(1488) TRAMPOLINE(1489) TRAMPOLINE(1490) TRAMPOLINE(1491) TRAMPOLINE(1492) TRAMPOLINE(1493) TRAMPOLINE(1494) TRAMPOLINE(1495)
TRAMPOLINE(1496) TRAMPOLINE(1497) TRAMPOLINE(1498) TRAMPOLINE(1499) TRAMPOLINE(1500) TRAMPOLINE(1501) TRAMPOLINE(1502) TRAMPOLINE(1503)
TRAMPOLINE(1504) TRAMPOLINE(1505) TRAMPOLINE(1506) TRAMPOLINE(1507) TRAMPOLINE(1508) TRAMPOLINE(1509) TRAMPOLINE(1510) TRAMPOLINE(1511)
TRAMPOLINE(1512) TRAMPOLINE(1513) TRAMPOLINE(1514) TRAMPOLINE(1515) TRAMPOLINE(1516) TRAMPOLINE(1517) TRAMPOLINE(1518) TRAMPOLINE(1519)
TRAMPOLINE(1520) TRAMPOLINE(1521) TRAMPOLINE(1522) TRAMPOLINE(1523) TRAMPOLINE(1524) TRAMPOLINE(1525) TRAMPOLINE(1526) TRAMPOLINE(1527)
TRAMPOLINE(1528) TRAMPOLINE(1529) TRAMPOLINE(1530) TRAMPOLINE(1531) TRAMPOLINE(1532) TRAMPOLINE(1533) TRAMPOLINE(1534) TRAMPOLINE(1535)
TRAMPOLINE(1536) TRAMPOLINE(1537) TRAMPOLINE(1538) TRAMPOLINE(1539) TRAMPOLINE(1540) TRAMPOLINE(1541) TRAMPOLINE(1542) TRAMPOLINE(1543)
TRAMPOLINE(1544) TRAMPOLINE(1545) TRAMPOLINE(1546) TRAMPOLINE(1547) TRAMPOLINE(1548) TRAMPOLINE(1549) TRAMPOLINE(1550) TRAMPOLINE(1551)
TRAMPOLINE(1552) TRAMPOLINE(1553) TRAMPOLINE(1554) TRAMPOLINE(1555) TRAMPOLINE(1556) TRAMPOLINE(1557) TRAMPOLINE(1558) TRAMPOLINE(1559)
TRAMPOLINE(1560) TRAMPOLINE(1561) TRAMPOLINE(1562) TRAMPOLINE(1563) TRAMPOLINE(1564) TRAMPOLINE(1565) TRAMPOLINE(1566) TRAMPOLINE(1567)
TRAMPOLINE(1568) TRAMPOLINE(1569) TRAMPOLINE(1570) TRAMPOLINE(1571) TRAMPOLINE(1572) TRAMPOLINE(1573) TRAMPOLINE(1574) TRAMPOLINE(1575)
TRAMPOLINE(1576) TRAMPOLINE(1577) TRAMPOLINE(1578) TRAMPOLINE(1579) TRAMPOLINE(1580) TRAMPOLINE(1581) TRAMPOLINE(1582) TRAMPOLINE(1583)
TRAMPOLINE(1584) TRAMPOLINE(1585) TRAMPOLINE(1586) TRAMPOLINE(1587) TRAMPOLINE(1588) TRAMPOLINE(1589) TRAMPOLINE(1590) TRAMPOLINE(1591)
TRAMPOLINE(1592) TRAMPOLINE(1593) TRAMPOLINE(1594) TRAMPOLINE(1595) TRAMPOLINE(1596) TRAMPOLINE(1597) TRAMPOLINE(1598) TRAMPOLINE(1599)
TRAMPOLINE(1600) TRAMPOLINE(1601) TRAMPOLINE(1602) TRAMPOLINE(1603) TRAMPOLINE(1604) TRAMPOLINE(1605) TRAMPOLINE(1606) TRAMPOLINE(1607)
TRAMPOLINE(1608) TRAMPOLINE(1609) TRAMPOLINE(1610) TRAMPOLINE(1611) TRAMPOLINE(1612) TRAMPOLINE(1613) TRAMPOLINE(1614) TRAMPOLINE(1615)
TRAMPOLINE(1616) TRAMPOLINE(1617) TRAMPOLINE(1618) TRAMPOLINE(1619) TRAMPOLINE(1620) TRAMPOLINE(1621) TRAMPOLINE(1622) TRAMPOLINE(1623)
TRAMPOLINE(1624) TRAMPOLINE(1625) TRAMPOLINE(1626) TRAMPOLINE(1627) TRAMPOLINE(1628) TRAMPOLINE(1629) TRAMPOLINE(1630) TRAMPOLINE(1631)
TRAMPOLINE(1632) TRAMPOLINE(1633) TRAMPOLINE(1634) TRAMPOLINE(1635) TRAMPOLINE(1636) TRAMPOLINE(1637) TRAMPOLINE(1638) TRAMPOLINE(1639)
TRAMPOLINE(1640) TRAMPOLINE(1641) TRAMPOLINE(1642) TRAMPOLINE(1643) TRAMPOLINE(1644) TRAMPOLINE(1645) TRAMPOLINE(1646) TRAMPOLINE(1647)
TRAMPOLINE(1648) TRAMPOLINE(1649) TRAMPOLINE(1650) TRAMPOLINE(1651) TRAMPOLINE(1652) TRAMPOLINE(1653) TRAMPOLINE(1654) TRAMPOLINE(1655)
TRAMPOLINE(1656) TRAMPOLINE(1657) TRAMPOLINE(1658) TRAMPOLINE(1659) TRAMPOLINE(1660) TRAMPOLINE(1661) TRAMPOLINE(1662) TRAMPOLINE(1663)
TRAMPOLINE(1664) TRAMPOLINE(1665) TRAMPOLINE(1666) TRAMPOLINE(1667) TRAMPOLINE(1668) TRAMPOLINE(1669) TRAMPOLINE(1670) TRAMPOLINE(1671)
TRAMPOLINE(1672) TRAMPOLINE(1673) TRAMPOLINE(1674) TRAMPOLINE(1675) TRAMPOLINE(1676) TRAMPOLINE(1677) TRAMPOLINE(1678) TRAMPOLINE(1679)
TRAMPOLINE(1680) TRAMPOLINE(1681) TRAMPOLINE(1682) TRAMPOLINE(1683) TRAMPOLINE(1684) TRAMPOLINE(1685) TRAMPOLINE(1686) TRAMPOLINE(1687)
TRAMPOLINE(1688) TRAMPOLINE(1689) TRAMPOLINE(1690) TRAMPOLINE(1691) TRAMPOLINE(1692) TRAMPOLINE(1693) TRAMPOLINE(1694) TRAMPOLINE(1695)
TRAMPOLINE(1696) TRAMPOLINE(1697) TRAMPOLINE(1698) TRAMPOLINE(1699) TRAMPOLINE(1700) TRAMPOLINE(1701) TRAMPOLINE(1702) TRAMPOLINE(1703)
TRAMPOLINE(1704) TRAMPOLINE(1705) TRAMPOLINE(1706) TRAMPOLINE(1707) TRAMPOLINE(1708) TRAMPOLINE(1709) TRAMPOLINE(1710) TRAMPOLINE(1711)
TRAMPOLINE(1712) TRAMPOLINE(1713) TRAMPOLINE(1714) TRAMPOLINE(1715) TRAMPOLINE(1716) TRAMPOLINE(1717) TRAMPOLINE(1718) TRAMPOLINE(1719)
TRAMPOLINE(1720) TRAMPOLINE(1721) TRAMPOLINE(1722) TRAMPOLINE(1723) TRAMPOLINE(1724) TRAMPOLINE(1725) TRAMPOLINE(1726) TRAMPOLINE(1727)
TRAMPOLINE(1728) TRAMPOLINE(1729) TRAMPOLINE(1730) TRAMPOLINE(1731) TRAMPOLINE(1732) TRAMPOLINE(1733) TRAMPOLINE(1734) TRAMPOLINE(1735)
TRAMPOLINE(1736) TRAMPOLINE(1737) TRAMPOLINE(1738) TRAMPOLINE(1739) TRAMPOLINE(1740) TRAMPOLINE(1741) TRAMPOLINE(1742) TRAMPOLINE(1743)
TRAMPOLINE(1744) TRAMPOLINE(1745) TRAMPOLINE(1746) TRAMPOLINE(1747) TRAMPOLINE(1748) TRAMPOLINE(1749) TRAMPOLINE(1750) TRAMPOLINE(1751)
TRAMPOLINE(1752) TRAMPOLINE(1753) TRAMPOLINE(1754) TRAMPOLINE(1755) TRAMPOLINE(1756) TRAMPOLINE(1757) TRAMPOLINE(1758) TRAMPOLINE(1759)
TRAMPOLINE(1760) TRAMPOLINE(1761) TRAMPOLINE(1762) TRAMPOLINE(1763) TRAMPOLINE(1764) TRAMPOLINE(1765) TRAMPOLINE(1766) TRAMPOLINE(1767)
TRAMPOLINE(1768) TRAMPOLINE(1769) TRAMPOLINE(1770) TRAMPOLINE(1771) TRAMPOLINE(1772) TRAMPOLINE(1773) TRAMPOLINE(1774) TRAMPOLINE(1775)
TRAMPOLINE(1776) TRAMPOLINE(1777) TRAMPOLINE(1778) TRAMPOLINE(1779) TRAMPOLINE(1780) TRAMPOLINE(1781) TRAMPOLINE(1782) TRAMPOLINE(1783)
TRAMPOLINE(1784) TRAMPOLINE(1785) TRAMPOLINE(1786) TRAMPOLINE(1787) TRAMPOLINE(1788) TRAMPOLINE(1789) TRAMPOLINE(1790) TRAMPOLINE(1791)
TRAMPOLINE(1792) TRAMPOLINE(1793) TRAMPOLINE(1794) TRAMPOLINE(1795) TRAMPOLINE(1796) TRAMPOLINE(1797) TRAMPOLINE(1798) TRAMPOLINE(1799)
TRAMPOLINE(1800) TRAMPOLINE(1801) TRAMPOLINE(1802) TRAMPOLINE(1803) TRAMPOLINE(1804) TRAMPOLINE(1805) TRAMPOLINE(1806) TRAMPOLINE(1807)
TRAMPOLINE(1808) TRAMPOLINE(1809) TRAMPOLINE(1810) TRAMPOLINE(1811) TRAMPOLINE(1812) TRAMPOLINE(1813) TRAMPOLINE(1814) TRAMPOLINE(1815)
TRAMPOLINE(1816) TRAMPOLINE(1817) TRAMPOLINE(1818) TRAMPOLINE(1819) TRAMPOLINE(1820) TRAMPOLINE(1821) TRAMPOLINE(1822) TRAMPOLINE(1823)
TRAMPOLINE(1824) TRAMPOLINE(1825) TRAMPOLINE(1826) TRAMPOLINE(1827) TRAMPOLINE(1828) TRAMPOLINE(1829) TRAMPOLINE(1830) TRAMPOLINE(1831)
TRAMPOLINE(1832) TRAMPOLINE(1833) TRAMPOLINE(1834) TRAMPOLINE(1835) TRAMPOLINE(1836) TRAMPOLINE(1837) TRAMPOLINE(1838) TRAMPOLINE(1839)
TRAMPOLINE(1840) TRAMPOLINE(1841) TRAMPOLINE(1842) TRAMPOLINE(1843) TRAMPOLINE(1844) TRAMPOLINE(1845) TRAMPOLINE(1846) TRAMPOLINE(1847)
TRAMPOLINE(1848) TRAMPOLINE(1849) TRAMPOLINE(1850) TRAMPOLINE(1851) TRAMPOLINE(1852) TRAMPOLINE(1853) TRAMPOLINE(1854) TRAMPOLINE(1855)
TRAMPOLINE(1856) TRAMPOLINE(1857) TRAMPOLINE(1858) TRAMPOLINE(1859) TRAMPOLINE(1860) TRAMPOLINE(1861) TRAMPOLINE(1862) TRAMPOLINE(1863)
TRAMPOLINE(1864) TRAMPOLINE(1865) TRAMPOLINE(1866) TRAMPOLINE(1867) TRAMPOLINE(1868) TRAMPOLINE(1869) TRAMPOLINE(1870) TRAMPOLINE(1871)
TRAMPOLINE(1872) TRAMPOLINE(1873) TRAMPOLINE(1874) TRAMPOLINE(1875) TRAMPOLINE(1876) TRAMPOLINE(1877) TRAMPOLINE(1878) TRAMPOLINE(1879)
TRAMPOLINE(1880) TRAMPOLINE(1881) TRAMPOLINE(1882) TRAMPOLINE(1883) TRAMPOLINE(1884) TRAMPOLINE(1885) TRAMPOLINE(1886) TRAMPOLINE(1887)
TRAMPOLINE(1888) TRAMPOLINE(1889) TRAMPOLINE(1890) TRAMPOLINE(1891) TRAMPOLINE(1892) TRAMPOLINE(1893) TRAMPOLINE(1894) TRAMPOLINE(1895)
TRAMPOLINE(1896) TRAMPOLINE(1897) TRAMPOLINE(1898) TRAMPOLINE(1899) TRAMPOLINE(1900) TRAMPOLINE(1901) TRAMPOLINE(1902) TRAMPOLINE(1903)
TRAMPOLINE(1904) TRAMPOLINE(1905) TRAMPOLINE(1906) TRAMPOLINE(1907) TRAMPOLINE(1908) TRAMPOLINE(1909) TRAMPOLINE(1910) TRAMPOLINE(1911)
TRAMPOLINE(1912) TRAMPOLINE(1913) TRAMPOLINE(1914) TRAMPOLINE(1915) TRAMPOLINE(1916) TRAMPOLINE(1917) TRAMPOLINE(1918) TRAMPOLINE(1919)
TRAMPOLINE(1920) TRAMPOLINE(1921) TRAMPOLINE(1922) TRAMPOLINE(1923) TRAMPOLINE(1924) TRAMPOLINE(1925) TRAMPOLINE(1926) TRAMPOLINE(1927)
TRAMPOLINE(1928) TRAMPOLINE(1929) TRAMPOLINE(1930) TRAMPOLINE(1931) TRAMPOLINE(1932) TRAMPOLINE(1933) TRAMPOLINE(1934) TRAMPOLINE(1935)
TRAMPOLINE(1936) TRAMPOLINE(1937) TRAMPOLINE(1938) TRAMPOLINE(1939) TRAMPOLINE(1940) TRAMPOLINE(1941) TRAMPOLINE(1942) TRAMPOLINE(1943)
TRAMPOLINE(1944) TRAMPOLINE(1945) TRAMPOLINE(1946) TRAMPOLINE(1947) TRAMPOLINE(1948) TRAMPOLINE(1949) TRAMPOLINE(1950) TRAMPOLINE(1951)
TRAMPOLINE(1952) TRAMPOLINE(1953) TRAMPOLINE(1954) TRAMPOLINE(1955) TRAMPOLINE(1956) TRAMPOLINE(1957) TRAMPOLINE(1958) TRAMPOLINE(1959)
TRAMPOLINE(1960) TRAMPOLINE(1961) TRAMPOLINE(1962) TRAMPOLINE(1963) TRAMPOLINE(1964) TRAMPOLINE(1965) TRAMPOLINE(1966) TRAMPOLINE(1967)
TRAMPOLINE(1968) TRAMPOLINE(1969) TRAMPOLINE(1970) TRAMPOLINE(1971) TRAMPOLINE(1972) TRAMPOLINE(1973) TRAMPOLINE(1974) TRAMPOLINE(1975)
TRAMPOLINE(1976) TRAMPOLINE(1977) TRAMPOLINE(1978) TRAMPOLINE(1979) TRAMPOLINE(1980) TRAMPOLINE(1981) TRAMPOLINE(1982) TRAMPOLINE(1983)
TRAMPOLINE(1984) TRAMPOLINE(1985) TRAMPOLINE(1986) TRAMPOLINE(1987) TRAMPOLINE(1988) TRAMPOLINE(1989) TRAMPOLINE(1990) TRAMPOLINE(1991)
TRAMPOLINE(1992) TRAMPOLINE(1993) TRAMPOLINE(1994) TRAMPOLINE(1995) TRAMPOLINE(1996) TRAMPOLINE(1997) TRAMPOLINE(1998) TRAMPOLINE(1999)
TRAMPOLINE(2000) TRAMPOLINE(2001) TRAMPOLINE(2002) TRAMPOLINE(2003) TRAMPOLINE(2004) TRAMPOLINE(2005) TRAMPOLINE(2006) TRAMPOLINE(2007)
TRAMPOLINE(2008) TRAMPOLINE(2009) TRAMPOLINE(2010) TRAMPOLINE(2011) TRAMPOLINE(2012) TRAMPOLINE(2013) TRAMPOLINE(2014) TRAMPOLINE(2015)
TRAMPOLINE(2016) TRAMPOLINE(2017) TRAMPOLINE(2018) TRAMPOLINE(2019) TRAMPOLINE(2020) TRAMPOLINE(2021) TRAMPOLINE(2022) TRAMPOLINE(2023)
TRAMPOLINE(2024) TRAMPOLINE(2025) TRAMPOLINE(2026) TRAMPOLINE(2027) TRAMPOLINE(2028) TRAMPOLINE(2029) TRAMPOLINE(2030) TRAMPOLINE(2031)
TRAMPOLINE(2032) TRAMPOLINE(2033) TRAMPOLINE(2034) TRAMPOLINE(2035) TRAMPOLINE(2036) TRAMPOLINE(2037) TRAMPOLINE(2038) TRAMPOLINE(2039)
TRAMPOLINE(2040) TRAMPOLINE(2041) TRAMPOLINE(2042) TRAMPOLINE(2043) TRAMPOLINE(2044) TRAMPOLINE(2045) TRAMPOLINE(2046) TRAMPOLINE(2047)
TRAMPOLINE(2048) TRAMPOLINE(2049) TRAMPOLINE(2050) TRAMPOLINE(2051) TRAMPOLINE(2052) TRAMPOLINE(2053) TRAMPOLINE(2054) TRAMPOLINE(2055)
TRAMPOLINE(2056) TRAMPOLINE(2057) TRAMPOLINE(2058) TRAMPOLINE(2059) TRAMPOLINE(2060) TRAMPOLINE(2061) TRAMPOLINE(2062) TRAMPOLINE(2063)
TRAMPOLINE(2064) TRAMPOLINE(2065) TRAMPOLINE(2066) TRAMPOLINE(2067) TRAMPOLINE(2068) TRAMPOLINE(2069) TRAMPOLINE(2070) TRAMPOLINE(2071)
TRAMPOLINE(2072) TRAMPOLINE(2073) TRAMPOLINE(2074) TRAMPOLINE(2075) TRAMPOLINE(2076) TRAMPOLINE(2077) TRAMPOLINE(2078) TRAMPOLINE(2079)
TRAMPOLINE(2080) TRAMPOLINE(2081) TRAMPOLINE(2082) TRAMPOLINE(2083) TRAMPOLINE(2084) TRAMPOLINE(2085) TRAMPOLINE(2086) TRAMPOLINE(2087)
TRAMPOLINE(2088) TRAMPOLINE(2089) TRAMPOLINE(2090) TRAMPOLINE(2091) TRAMPOLINE(2092) TRAMPOLINE(2093) TRAMPOLINE(2094) TRAMPOLINE(2095)
TRAMPOLINE(2096) TRAMPOLINE(2097) TRAMPOLINE(2098) TRAMPOLINE(2099) TRAMPOLINE(2100) TRAMPOLINE(2101) TRAMPOLINE(2102) TRAMPOLINE(2103)
TRAMPOLINE(2104) TRAMPOLINE(2105) TRAMPOLINE(2106) TRAMPOLINE(2107) TRAMPOLINE(2108) TRAMPOLINE(2109) TRAMPOLINE(2110) TRAMPOLINE(2111)
TRAMPOLINE(2112) TRAMPOLINE(2113) TRAMPOLINE(2114) TRAMPOLINE(2115) TRAMPOLINE(2116) TRAMPOLINE(2117) TRAMPOLINE(2118) TRAMPOLINE(2119)
TRAMPOLINE(2120) TRAMPOLINE(2121) TRAMPOLINE(2122) TRAMPOLINE(2123) TRAMPOLINE(2124) TRAMPOLINE(2125) TRAMPOLINE(2126) TRAMPOLINE(2127)
TRAMPOLINE(2128) TRAMPOLINE(2129) TRAMPOLINE(2130) TRAMPOLINE(2131) TRAMPOLINE(2132) TRAMPOLINE(2133) TRAMPOLINE(2134) TRAMPOLINE(2135)
TRAMPOLINE(2136) TRAMPOLINE(2137) TRAMPOLINE(2138) TRAMPOLINE(2139) TRAMPOLINE(2140) TRAMPOLINE(2141) TRAMPOLINE(2142) TRAMPOLINE(2143)
TRAMPOLINE(2144) TRAMPOLINE(2145) TRAMPOLINE(2146) TRAMPOLINE(2147) TRAMPOLINE(2148) TRAMPOLINE(2149) TRAMPOLINE(2150) TRAMPOLINE(2151)
TRAMPOLINE(2152) TRAMPOLINE(2153) TRAMPOLINE(2154) TRAMPOLINE(2155) TRAMPOLINE(2156) TRAMPOLINE(2157) TRAMPOLINE(2158) TRAMPOLINE(2159)
TRAMPOLINE(2160) TRAMPOLINE(2161) TRAMPOLINE(2162) TRAMPOLINE(2163) TRAMPOLINE(2164) TRAMPOLINE(2165) TRAMPOLINE(2166) TRAMPOLINE(2167)
TRAMPOLINE(2168) TRAMPOLINE(2169) TRAMPOLINE(2170) TRAMPOLINE(2171) TRAMPOLINE(2172) TRAMPOLINE(2173) TRAMPOLINE(2174) TRAMPOLINE(2175)
TRAMPOLINE(2176) TRAMPOLINE(2177) TRAMPOLINE(2178) TRAMPOLINE(2179) TRAMPOLINE(2180) TRAMPOLINE(2181) TRAMPOLINE(2182) TRAMPOLINE(2183)
TRAMPOLINE(2184) TRAMPOLINE(2185) TRAMPOLINE(2186) TRAMPOLINE(2187) TRAMPOLINE(2188) TRAMPOLINE(2189) TRAMPOLINE(2190) TRAMPOLINE(2191)
TRAMPOLINE(2192) TRAMPOLINE(2193) TRAMPOLINE(2194) TRAMPOLINE(2195) TRAMPOLINE(2196) TRAMPOLINE(2197) TRAMPOLINE(2198) TRAMPOLINE(2199)
TRAMPOLINE(2200) TRAMPOLINE(2201) TRAMPOLINE(2202) TRAMPOLINE(2203) TRAMPOLINE(2204) TRAMPOLINE(2205) TRAMPOLINE(2206) TRAMPOLINE(2207)
TRAMPOLINE(2208) TRAMPOLINE(2209) TRAMPOLINE(2210) TRAMPOLINE(2211) TRAMPOLINE(2212) TRAMPOLINE(2213) TRAMPOLINE(2214) TRAMPOLINE(2215)
TRAMPOLINE(2216) TRAMPOLINE(2217) TRAMPOLINE(2218) TRAMPOLINE(2219) TRAMPOLINE(2220) TRAMPOLINE(2221) TRAMPOLINE(2222) TRAMPOLINE(2223)
TRAMPOLINE(2224) TRAMPOLINE(2225) TRAMPOLINE(2226) TRAMPOLINE(2227) TRAMPOLINE(2228) TRAMPOLINE(2229) TRAMPOLINE(2230) TRAMPOLINE(2231)
TRAMPOLINE(2232) TRAMPOLINE(2233) TRAMPOLINE(2234) TRAMPOLINE(2235) TRAMPOLINE(2236) TRAMPOLINE(2237) TRAMPOLINE(2238) TRAMPOLINE(2239)
TRAMPOLINE(2240) TRAMPOLINE(2241) TRAMPOLINE(2242) TRAMPOLINE(2243) TRAMPOLINE(2244) TRAMPOLINE(2245) TRAMPOLINE(2246) TRAMPOLINE(2247)
TRAMPOLINE(2248) TRAMPOLINE(2249) TRAMPOLINE(2250) TRAMPOLINE(2251) TRAMPOLINE(2252) TRAMPOLINE(2253) TRAMPOLINE(2254) TRAMPOLINE(2255)
TRAMPOLINE(2256) TRAMPOLINE(2257) TRAMPOLINE(2258) TRAMPOLINE(2259) TRAMPOLINE(2260) TRAMPOLINE(2261) TRAMPOLINE(2262) TRAMPOLINE(2263)
TRAMPOLINE(2264) TRAMPOLINE(2265) TRAMPOLINE(2266) TRAMPOLINE(2267) TRAMPOLINE(2268) TRAMPOLINE(2269) TRAMPOLINE(2270) TRAMPOLINE(2271)
TRAMPOLINE(2272) TRAMPOLINE(2273) TRAMPOLINE(2274) TRAMPOLINE(2275) TRAMPOLINE(2276) TRAMPOLINE(2277) TRAMPOLINE(2278) TRAMPOLINE(2279)
TRAMPOLINE(2280) TRAMPOLINE(2281) TRAMPOLINE(2282) TRAMPOLINE(2283) TRAMPOLINE(2284) TRAMPOLINE(2285) TRAMPOLINE(2286) TRAMPOLINE(2287)
TRAMPOLINE(2288) TRAMPOLINE(2289) TRAMPOLINE(2290) TRAMPOLINE(2291) TRAMPOLINE(2292) TRAMPOLINE(2293) TRAMPOLINE(2294) TRAMPOLINE(2295)
TRAMPOLINE(2296) TRAMPOLINE(2297) TRAMPOLINE(2298) TRAMPOLINE(2299) TRAMPOLINE(2300) TRAMPOLINE(2301) TRAMPOLINE(2302) TRAMPOLINE(2303)
TRAMPOLINE(2304) TRAMPOLINE(2305) TRAMPOLINE(2306) TRAMPOLINE(2307) TRAMPOLINE(2308) TRAMPOLINE(2309) TRAMPOLINE(2310) TRAMPOLINE(2311)
TRAMPOLINE(2312) TRAMPOLINE(2313) TRAMPOLINE(2314) TRAMPOLINE(2315) TRAMPOLINE(2316) TRAMPOLINE(2317) TRAMPOLINE(2318) TRAMPOLINE(2319)
TRAMPOLINE(2320) TRAMPOLINE(2321) TRAMPOLINE(2322) TRAMPOLINE(2323) TRAMPOLINE(2324) TRAMPOLINE(2325) TRAMPOLINE(2326) TRAMPOLINE(2327)
TRAMPOLINE(2328) TRAMPOLINE(2329) TRAMPOLINE(2330) TRAMPOLINE(2331) TRAMPOLINE(2332) TRAMPOLINE(2333) TRAMPOLINE(2334) TRAMPOLINE(2335)
TRAMPOLINE(2336) TRAMPOLINE(2337) TRAMPOLINE(2338) TRAMPOLINE(2339) TRAMPOLINE(2340) TRAMPOLINE(2341) TRAMPOLINE(2342) TRAMPOLINE(2343)
TRAMPOLINE(2344) TRAMPOLINE(2345) TRAMPOLINE(2346) TRAMPOLINE(2347) TRAMPOLINE(2348) TRAMPOLINE(2349) TRAMPOLINE(2350) TRAMPOLINE(2351)
TRAMPOLINE(2352) TRAMPOLINE(2353) TRAMPOLINE(2354) TRAMPOLINE(2355) TRAMPOLINE(2356) TRAMPOLINE(2357) TRAMPOLINE(2358) TRAMPOLINE(2359)
TRAMPOLINE(2360) TRAMPOLINE(2361) TRAMPOLINE(2362) TRAMPOLINE(2363) TRAMPOLINE(2364) TRAMPOLINE(2365) TRAMPOLINE(2366) TRAMPOLINE(2367)
TRAMPOLINE(2368) TRAMPOLINE(2369) TRAMPOLINE(2370) TRAMPOLINE(2371) TRAMPOLINE(2372) TRAMPOLINE(2373) TRAMPOLINE(2374) TRAMPOLINE(2375)
TRAMPOLINE(2376) TRAMPOLINE(2377) TRAMPOLINE(2378) TRAMPOLINE(2379) TRAMPOLINE(2380) TRAMPOLINE(2381) TRAMPOLINE(2382) TRAMPOLINE(2383)
TRAMPOLINE(2384) TRAMPOLINE(2385) TRAMPOLINE(2386) TRAMPOLINE(2387) TRAMPOLINE(2388) TRAMPOLINE(2389) TRAMPOLINE(2390) TRAMPOLINE(2391)
TRAMPOLINE(2392) TRAMPOLINE(2393) TRAMPOLINE(2394) TRAMPOLINE(2395) TRAMPOLINE(2396) TRAMPOLINE(2397) TRAMPOLINE(2398) TRAMPOLINE(2399)
TRAMPOLINE(2400) TRAMPOLINE(2401) TRAMPOLINE(2402) TRAMPOLINE(2403) TRAMPOLINE(2404) TRAMPOLINE(2405) TRAMPOLINE(2406) TRAMPOLINE(2407)
TRAMPOLINE(2408) TRAMPOLINE(2409) TRAMPOLINE(2410) TRAMPOLINE(2411) TRAMPOLINE(2412) TRAMPOLINE(2413) TRAMPOLINE(2414) TRAMPOLINE(2415)
TRAMPOLINE(2416) TRAMPOLINE(2417) TRAMPOLINE(2418) TRAMPOLINE(2419) TRAMPOLINE(2420) TRAMPOLINE(2421) TRAMPOLINE(2422) TRAMPOLINE(2423)
TRAMPOLINE(2424) TRAMPOLINE(2425) TRAMPOLINE(2426) TRAMPOLINE(2427) TRAMPOLINE(2428) TRAMPOLINE(2429) TRAMPOLINE(2430) TRAMPOLINE(2431)
TRAMPOLINE(2432) TRAMPOLINE(2433) TRAMPOLINE(2434) TRAMPOLINE(2435) TRAMPOLINE(2436) TRAMPOLINE(2437) TRAMPOLINE(2438) TRAMPOLINE(2439)
TRAMPOLINE(2440) TRAMPOLINE(2441) TRAMPOLINE(2442) TRAMPOLINE(2443) TRAMPOLINE(2444) TRAMPOLINE(2445) TRAMPOLINE(2446) TRAMPOLINE(2447)
TRAMPOLINE(2448) TRAMPOLINE(2449) TRAMPOLINE(2450) TRAMPOLINE(2451) TRAMPOLINE(2452) TRAMPOLINE(2453) TRAMPOLINE(2454) TRAMPOLINE(2455)
TRAMPOLINE(2456) TRAMPOLINE(2457) TRAMPOLINE(2458) TRAMPOLINE(2459) TRAMPOLINE(2460) TRAMPOLINE(2461) TRAMPOLINE(2462) TRAMPOLINE(2463)
TRAMPOLINE(2464) TRAMPOLINE(2465) TRAMPOLINE(2466) TRAMPOLINE(2467) TRAMPOLINE(2468) TRAMPOLINE(2469) TRAMPOLINE(2470) TRAMPOLINE(2471)
TRAMPOLINE(2472) TRAMPOLINE(2473) TRAMPOLINE(2474) TRAMPOLINE(2475) TRAMPOLINE(2476) TRAMPOLINE(2477) TRAMPOLINE(2478) TRAMPOLINE(2479)
TRAMPOLINE(2480) TRAMPOLINE(2481) TRAMPOLINE(2482) TRAMPOLINE(2483) TRAMPOLINE(2484) TRAMPOLINE(2485) TRAMPOLINE(2486) TRAMPOLINE(2487)
TRAMPOLINE(2488) TRAMPOLINE(2489) TRAMPOLINE(2490) TRAMPOLINE(2491) TRAMPOLINE(2492) TRAMPOLINE(2493) TRAMPOLINE(2494) TRAMPOLINE(2495)
TRAMPOLINE(2496) TRAMPOLINE(2497) TRAMPOLINE(2498) TRAMPOLINE(2499) TRAMPOLINE(2500) TRAMPOLINE(2501) TRAMPOLINE(2502) TRAMPOLINE(2503)
TRAMPOLINE(2504) TRAMPOLINE(2505) TRAMPOLINE(2506) TRAMPOLINE(2507) TRAMPOLINE(2508) TRAMPOLINE(2509) TRAMPOLINE(2510) TRAMPOLINE(2511)
TRAMPOLINE(2512) TRAMPOLINE(2513) TRAMPOLINE(2514) TRAMPOLINE(2515) TRAMPOLINE(2516) TRAMPOLINE(2517) TRAMPOLINE(2518) TRAMPOLINE(2519)
TRAMPOLINE(2520) TRAMPOLINE(2521) TRAMPOLINE(2522) TRAMPOLINE(2523) TRAMPOLINE(2524) TRAMPOLINE(2525) TRAMPOLINE(2526) TRAMPOLINE(2527)
TRAMPOLINE(2528) TRAMPOLINE(2529) TRAMPOLINE(2530) TRAMPOLINE(2531) TRAMPOLINE(2532) TRAMPOLINE(2533) TRAMPOLINE(2534) TRAMPOLINE(2535)
TRAMPOLINE(2536) TRAMPOLINE(2537) TRAMPOLINE(2538) TRAMPOLINE(2539) TRAMPOLINE(2540) TRAMPOLINE(2541) TRAMPOLINE(2542) TRAMPOLINE(2543)
TRAMPOLINE(2544) TRAMPOLINE(2545) TRAMPOLINE(2546) TRAMPOLINE(2547) TRAMPOLINE(2548) TRAMPOLINE(2549) TRAMPOLINE(2550) TRAMPOLINE(2551)
TRAMPOLINE(2552) TRAMPOLINE(2553) TRAMPOLINE(2554) TRAMPOLINE(2555) TRAMPOLINE(2556) TRAMPOLINE(2557) TRAMPOLINE(2558) TRAMPOLINE(2559)
TRAMPOLINE(2560) TRAMPOLINE(2561) TRAMPOLINE(2562) TRAMPOLINE(2563) TRAMPOLINE(2564) TRAMPOLINE(2565) TRAMPOLINE(2566) TRAMPOLINE(2567)
TRAMPOLINE(2568) TRAMPOLINE(2569) TRAMPOLINE(2570) TRAMPOLINE(2571) TRAMPOLINE(2572) TRAMPOLINE(2573) TRAMPOLINE(2574) TRAMPOLINE(2575)
TRAMPOLINE(2576) TRAMPOLINE(2577) TRAMPOLINE(2578) TRAMPOLINE(2579) TRAMPOLINE(2580) TRAMPOLINE(2581) TRAMPOLINE(2582) TRAMPOLINE(2583)
TRAMPOLINE(2584) TRAMPOLINE(2585) TRAMPOLINE(2586) TRAMPOLINE(2587) TRAMPOLINE(2588) TRAMPOLINE(2589) TRAMPOLINE(2590) TRAMPOLINE(2591)
TRAMPOLINE(2592) TRAMPOLINE(2593) TRAMPOLINE(2594) TRAMPOLINE(2595) TRAMPOLINE(2596) TRAMPOLINE(2597) TRAMPOLINE(2598) TRAMPOLINE(2599)
TRAMPOLINE(2600) TRAMPOLINE(2601) TRAMPOLINE(2602) TRAMPOLINE(2603) TRAMPOLINE(2604) TRAMPOLINE(2605) TRAMPOLINE(2606) TRAMPOLINE(2607)
TRAMPOLINE(2608) TRAMPOLINE(2609) TRAMPOLINE(2610) TRAMPOLINE(2611) TRAMPOLINE(2612) TRAMPOLINE(2613) TRAMPOLINE(2614) TRAMPOLINE(2615)
TRAMPOLINE(2616) TRAMPOLINE(2617) TRAMPOLINE(2618) TRAMPOLINE(2619) TRAMPOLINE(2620) TRAMPOLINE(2621) TRAMPOLINE(2622) TRAMPOLINE(2623)
TRAMPOLINE(2624) TRAMPOLINE(2625) TRAMPOLINE(2626) TRAMPOLINE(2627) TRAMPOLINE(2628) TRAMPOLINE(2629) TRAMPOLINE(2630) TRAMPOLINE(2631)
TRAMPOLINE(2632) TRAMPOLINE(2633) TRAMPOLINE(2634) TRAMPOLINE(2635) TRAMPOLINE(2636) TRAMPOLINE(2637) TRAMPOLINE(2638) TRAMPOLINE(2639)
TRAMPOLINE(2640) TRAMPOLINE(2641) TRAMPOLINE(2642) TRAMPOLINE(2643) TRAMPOLINE(2644) TRAMPOLINE(2645) TRAMPOLINE(2646) TRAMPOLINE(2647)
TRAMPOLINE(2648) TRAMPOLINE(2649) TRAMPOLINE(2650) TRAMPOLINE(2651) TRAMPOLINE(2652) TRAMPOLINE(2653) TRAMPOLINE(2654) TRAMPOLINE(2655)
TRAMPOLINE(2656) TRAMPOLINE(2657) TRAMPOLINE(2658) TRAMPOLINE(2659) TRAMPOLINE(2660) TRAMPOLINE(2661) TRAMPOLINE(2662) TRAMPOLINE(2663)
TRAMPOLINE(2664) TRAMPOLINE(2665) TRAMPOLINE(2666) TRAMPOLINE(2667) TRAMPOLINE(2668) TRAMPOLINE(2669) TRAMPOLINE(2670) TRAMPOLINE(2671)
TRAMPOLINE(2672) TRAMPOLINE(2673) TRAMPOLINE(2674) TRAMPOLINE(2675) TRAMPOLINE(2676) TRAMPOLINE(2677) TRAMPOLINE(2678) TRAMPOLINE(2679)
TRAMPOLINE(2680) TRAMPOLINE(2681) TRAMPOLINE(2682) TRAMPOLINE(2683) TRAMPOLINE(2684) TRAMPOLINE(2685) TRAMPOLINE(2686) TRAMPOLINE(2687)
TRAMPOLINE(2688) TRAMPOLINE(2689) TRAMPOLINE(2690) TRAMPOLINE(2691) TRAMPOLINE(2692) TRAMPOLINE(2693) TRAMPOLINE(2694) TRAMPOLINE(2695)
TRAMPOLINE(2696) TRAMPOLINE(2697) TRAMPOLINE(2698) TRAMPOLINE(2699) TRAMPOLINE(2700) TRAMPOLINE(2701) TRAMPOLINE(2702) TRAMPOLINE(2703)
TRAMPOLINE(2704) TRAMPOLINE(2705) TRAMPOLINE(2706) TRAMPOLINE(2707) TRAMPOLINE(2708) TRAMPOLINE(2709) TRAMPOLINE(2710) TRAMPOLINE(2711)
TRAMPOLINE(2712) TRAMPOLINE(2713) TRAMPOLINE(2714) TRAMPOLINE(2715) TRAMPOLINE(2716) TRAMPOLINE(2717) TRAMPOLINE(2718) TRAMPOLINE(2719)
TRAMPOLINE(2720) TRAMPOLINE(2721) TRAMPOLINE(2722) TRAMPOLINE(2723) TRAMPOLINE(2724) TRAMPOLINE(2725) TRAMPOLINE(2726) TRAMPOLINE(2727)
TRAMPOLINE(2728) TRAMPOLINE(2729) TRAMPOLINE(2730) TRAMPOLINE(2731) TRAMPOLINE(2732) TRAMPOLINE(2733) TRAMPOLINE(2734) TRAMPOLINE(2735)
TRAMPOLINE(2736) TRAMPOLINE(2737) TRAMPOLINE(2738) TRAMPOLINE(2739) TRAMPOLINE(2740) TRAMPOLINE(2741) TRAMPOLINE(2742) TRAMPOLINE(2743)
TRAMPOLINE(2744) TRAMPOLINE(2745) TRAMPOLINE(2746) TRAMPOLINE(2747) TRAMPOLINE(2748) TRAMPOLINE(2749) TRAMPOLINE(2750) TRAMPOLINE(2751)
TRAMPOLINE(2752) TRAMPOLINE(2753) TRAMPOLINE(2754) TRAMPOLINE(2755) TRAMPOLINE(2756) TRAMPOLINE(2757) TRAMPOLINE(2758) TRAMPOLINE(2759)
TRAMPOLINE(2760) TRAMPOLINE(2761) TRAMPOLINE(2762) TRAMPOLINE(2763) TRAMPOLINE(2764) TRAMPOLINE(2765) TRAMPOLINE(2766) TRAMPOLINE(2767)
TRAMPOLINE(2768) TRAMPOLINE(2769) TRAMPOLINE(2770) TRAMPOLINE(2771) TRAMPOLINE(2772) TRAMPOLINE(2773) TRAMPOLINE(2774) TRAMPOLINE(2775)
TRAMPOLINE(2776) TRAMPOLINE(2777) TRAMPOLINE(2778) TRAMPOLINE(2779) TRAMPOLINE(2780) TRAMPOLINE(2781) TRAMPOLINE(2782) TRAMPOLINE(2783)
TRAMPOLINE(2784) TRAMPOLINE(2785) TRAMPOLINE(2786) TRAMPOLINE(2787) TRAMPOLINE(2788) TRAMPOLINE(2789) TRAMPOLINE(2790) TRAMPOLINE(2791)
TRAMPOLINE(2792) TRAMPOLINE(2793) TRAMPOLINE(2794) TRAMPOLINE(2795) TRAMPOLINE(2796) TRAMPOLINE(2797) TRAMPOLINE(2798) TRAMPOLINE(2799)
TRAMPOLINE(2800) TRAMPOLINE(2801) TRAMPOLINE(2802) TRAMPOLINE(2803) TRAMPOLINE(2804) TRAMPOLINE(2805) TRAMPOLINE(2806) TRAMPOLINE(2807)
TRAMPOLINE(2808) TRAMPOLINE(2809) TRAMPOLINE(2810) TRAMPOLINE(2811) TRAMPOLINE(2812) TRAMPOLINE(2813) TRAMPOLINE(2814) TRAMPOLINE(2815)
TRAMPOLINE(2816) TRAMPOLINE(2817) TRAMPOLINE(2818) TRAMPOLINE(2819) TRAMPOLINE(2820) TRAMPOLINE(2821) TRAMPOLINE(2822) TRAMPOLINE(2823)
TRAMPOLINE(2824) TRAMPOLINE(2825) TRAMPOLINE(2826) TRAMPOLINE(2827) TRAMPOLINE(2828) TRAMPOLINE(2829) TRAMPOLINE(2830) TRAMPOLINE(2831)
TRAMPOLINE(2832) TRAMPOLINE(2833) TRAMPOLINE(2834) TRAMPOLINE(2835) TRAMPOLINE(2836) TRAMPOLINE(2837) TRAMPOLINE(2838) TRAMPOLINE(2839)
TRAMPOLINE(2840) TRAMPOLINE(2841) TRAMPOLINE(2842) TRAMPOLINE(2843) TRAMPOLINE(2844) TRAMPOLINE(2845) TRAMPOLINE(2846) TRAMPOLINE(2847)
TRAMPOLINE(2848) TRAMPOLINE(2849) TRAMPOLINE(2850) TRAMPOLINE(2851) TRAMPOLINE(2852) TRAMPOLINE(2853) TRAMPOLINE(2854) TRAMPOLINE(2855)
TRAMPOLINE(2856) TRAMPOLINE(2857) TRAMPOLINE(2858) TRAMPOLINE(2859) TRAMPOLINE(2860) TRAMPOLINE(2861) TRAMPOLINE(2862) TRAMPOLINE(2863)
TRAMPOLINE(2864) TRAMPOLINE(2865) TRAMPOLINE(2866) TRAMPOLINE(2867) TRAMPOLINE(2868) TRAMPOLINE(2869) TRAMPOLINE(2870) TRAMPOLINE(2871)
TRAMPOLINE(2872) TRAMPOLINE(2873) TRAMPOLINE(2874) TRAMPOLINE(2875) TRAMPOLINE(2876) TRAMPOLINE(2877) TRAMPOLINE(2878) TRAMPOLINE(2879)
TRAMPOLINE(2880) TRAMPOLINE(2881) TRAMPOLINE(2882) TRAMPOLINE(2883) TRAMPOLINE(2884) TRAMPOLINE(2885) TRAMPOLINE(2886) TRAMPOLINE(2887)
TRAMPOLINE(2888) TRAMPOLINE(2889) TRAMPOLINE(2890) TRAMPOLINE(2891) TRAMPOLINE(2892) TRAMPOLINE(2893) TRAMPOLINE(2894) TRAMPOLINE(2895)
TRAMPOLINE(2896) TRAMPOLINE(2897) TRAMPOLINE(2898) TRAMPOLINE(2899) TRAMPOLINE(2900) TRAMPOLINE(2901) TRAMPOLINE(2902) TRAMPOLINE(2903)
TRAMPOLINE(2904) TRAMPOLINE(2905) TRAMPOLINE(2906) TRAMPOLINE(2907) TRAMPOLINE(2908) TRAMPOLINE(2909) TRAMPOLINE(2910) TRAMPOLINE(2911)
TRAMPOLINE(2912) TRAMPOLINE(2913) TRAMPOLINE(2914) TRAMPOLINE(2915) TRAMPOLINE(2916) TRAMPOLINE(2917) TRAMPOLINE(2918) TRAMPOLINE(2919)
TRAMPOLINE(2920) TRAMPOLINE(2921) TRAMPOLINE(2922) TRAMPOLINE(2923) TRAMPOLINE(2924) TRAMPOLINE(2925) TRAMPOLINE(2926) TRAMPOLINE(2927)
TRAMPOLINE(2928) TRAMPOLINE(2929) TRAMPOLINE(2930) TRAMPOLINE(2931) TRAMPOLINE(2932) TRAMPOLINE(2933) TRAMPOLINE(2934) TRAMPOLINE(2935)
TRAMPOLINE(2936) TRAMPOLINE(2937) TRAMPOLINE(2938) TRAMPOLINE(2939) TRAMPOLINE(2940) TRAMPOLINE(2941) TRAMPOLINE(2942) TRAMPOLINE(2943)
TRAMPOLINE(2944) TRAMPOLINE(2945) TRAMPOLINE(2946) TRAMPOLINE(2947) TRAMPOLINE(2948) TRAMPOLINE(2949) TRAMPOLINE(2950) TRAMPOLINE(2951)
TRAMPOLINE(2952) TRAMPOLINE(2953) TRAMPOLINE(2954) TRAMPOLINE(2955) TRAMPOLINE(2956) TRAMPOLINE(2957) TRAMPOLINE(2958) TRAMPOLINE(2959)
TRAMPOLINE(2960) TRAMPOLINE(2961) TRAMPOLINE(2962) TRAMPOLINE(2963) TRAMPOLINE(2964) TRAMPOLINE(2965) TRAMPOLINE(2966) TRAMPOLINE(2967)
TRAMPOLINE(2968) TRAMPOLINE(2969) TRAMPOLINE(2970) TRAMPOLINE(2971) TRAMPOLINE(2972) TRAMPOLINE(2973) TRAMPOLINE(2974) TRAMPOLINE(2975)
TRAMPOLINE(2976) TRAMPOLINE(2977) TRAMPOLINE(2978) TRAMPOLINE(2979) TRAMPOLINE(2980) TRAMPOLINE(2981) TRAMPOLINE(2982) TRAMPOLINE(2983)
TRAMPOLINE(2984) TRAMPOLINE(2985) TRAMPOLINE(2986) TRAMPOLINE(2987) TRAMPOLINE(2988) TRAMPOLINE(2989) TRAMPOLINE(2990) TRAMPOLINE(2991)
TRAMPOLINE(2992) TRAMPOLINE(2993) TRAMPOLINE(2994) TRAMPOLINE(2995) TRAMPOLINE(2996) TRAMPOLINE(2997) TRAMPOLINE(2998) TRAMPOLINE(2999)
TRAMPOLINE(3000) TRAMPOLINE(3001) TRAMPOLINE(3002) TRAMPOLINE(3003) TRAMPOLINE(3004) TRAMPOLINE(3005) TRAMPOLINE(3006) TRAMPOLINE(3007)
TRAMPOLINE(3008) TRAMPOLINE(3009) TRAMPOLINE(3010) TRAMPOLINE(3011) TRAMPOLINE(3012) TRAMPOLINE(3013) TRAMPOLINE(3014) TRAMPOLINE(3015)
TRAMPOLINE(3016) TRAMPOLINE(3017) TRAMPOLINE(3018) TRAMPOLINE(3019) TRAMPOLINE(3020) TRAMPOLINE(3021) TRAMPOLINE(3022) TRAMPOLINE(3023)
TRAMPOLINE(3024) TRAMPOLINE(3025) TRAMPOLINE(3026) TRAMPOLINE(3027) TRAMPOLINE(3028) TRAMPOLINE(3029) TRAMPOLINE(3030) TRAMPOLINE(3031)
TRAMPOLINE(3032) TRAMPOLINE(3033) TRAMPOLINE(3034) TRAMPOLINE(3035) TRAMPOLINE(3036) TRAMPOLINE(3037) TRAMPOLINE(3038) TRAMPOLINE(3039)
TRAMPOLINE(3040) TRAMPOLINE(3041) TRAMPOLINE(3042) TRAMPOLINE(3043) TRAMPOLINE(3044) TRAMPOLINE(3045) TRAMPOLINE(3046) TRAMPOLINE(3047)
TRAMPOLINE(3048) TRAMPOLINE(3049) TRAMPOLINE(3050) TRAMPOLINE(3051) TRAMPOLINE(3052) TRAMPOLINE(3053) TRAMPOLINE(3054) TRAMPOLINE(3055)
TRAMPOLINE(3056) TRAMPOLINE(3057) TRAMPOLINE(3058) TRAMPOLINE(3059) TRAMPOLINE(3060) TRAMPOLINE(3061) TRAMPOLINE(3062) TRAMPOLINE(3063)
TRAMPOLINE(3064) TRAMPOLINE(3065) TRAMPOLINE(3066) TRAMPOLINE(3067) TRAMPOLINE(3068) TRAMPOLINE(3069) TRAMPOLINE(3070) TRAMPOLINE(3071)
TRAMPOLINE(3072) TRAMPOLINE(3073) TRAMPOLINE(3074) TRAMPOLINE(3075) TRAMPOLINE(3076) TRAMPOLINE(3077) TRAMPOLINE(3078) TRAMPOLINE(3079)
TRAMPOLINE(3080) TRAMPOLINE(3081) TRAMPOLINE(3082) TRAMPOLINE(3083) TRAMPOLINE(3084) TRAMPOLINE(3085) TRAMPOLINE(3086) TRAMPOLINE(3087)
TRAMPOLINE(3088) TRAMPOLINE(3089) TRAMPOLINE(3090) TRAMPOLINE(3091) TRAMPOLINE(3092) TRAMPOLINE(3093) TRAMPOLINE(3094) TRAMPOLINE(3095)
TRAMPOLINE(3096) TRAMPOLINE(3097) TRAMPOLINE(3098) TRAMPOLINE(3099) TRAMPOLINE(3100) TRAMPOLINE(3101) TRAMPOLINE(3102) TRAMPOLINE(3103)
TRAMPOLINE(3104) TRAMPOLINE(3105) TRAMPOLINE(3106) TRAMPOLINE(3107) TRAMPOLINE(3108) TRAMPOLINE(3109) TRAMPOLINE(3110) TRAMPOLINE(3111)
TRAMPOLINE(3112) TRAMPOLINE(3113) TRAMPOLINE(3114) TRAMPOLINE(3115) TRAMPOLINE(3116) TRAMPOLINE(3117) TRAMPOLINE(3118) TRAMPOLINE(3119)
TRAMPOLINE(3120) TRAMPOLINE(3121) TRAMPOLINE(3122) TRAMPOLINE(3123) TRAMPOLINE(3124) TRAMPOLINE(3125) TRAMPOLINE(3126) TRAMPOLINE(3127)
TRAMPOLINE(3128) TRAMPOLINE(3129) TRAMPOLINE(3130) TRAMPOLINE(3131) TRAMPOLINE(3132) TRAMPOLINE(3133) TRAMPOLINE(3134) TRAMPOLINE(3135)
TRAMPOLINE(3136) TRAMPOLINE(3137) TRAMPOLINE(3138) TRAMPOLINE(3139) TRAMPOLINE(3140) TRAMPOLINE(3141) TRAMPOLINE(3142) TRAMPOLINE(3143)
TRAMPOLINE(3144) TRAMPOLINE(3145) TRAMPOLINE(3146) TRAMPOLINE(3147) TRAMPOLINE(3148) TRAMPOLINE(3149) TRAMPOLINE(3150) TRAMPOLINE(3151)
TRAMPOLINE(3152) TRAMPOLINE(3153) TRAMPOLINE(3154) TRAMPOLINE(3155) TRAMPOLINE(3156) TRAMPOLINE(3157) TRAMPOLINE(3158) TRAMPOLINE(3159)
TRAMPOLINE(3160) TRAMPOLINE(3161) TRAMPOLINE(3162) TRAMPOLINE(3163) TRAMPOLINE(3164) TRAMPOLINE(3165) TRAMPOLINE(3166) TRAMPOLINE(3167)
TRAMPOLINE(3168) TRAMPOLINE(3169) TRAMPOLINE(3170) TRAMPOLINE(3171) TRAMPOLINE(3172) TRAMPOLINE(3173) TRAMPOLINE(3174) TRAMPOLINE(3175)
TRAMPOLINE(3176) TRAMPOLINE(3177) TRAMPOLINE(3178) TRAMPOLINE(3179) TRAMPOLINE(3180) TRAMPOLINE(3181) TRAMPOLINE(3182) TRAMPOLINE(3183)
TRAMPOLINE(3184) TRAMPOLINE(3185) TRAMPOLINE(3186) TRAMPOLINE(3187) TRAMPOLINE(3188) TRAMPOLINE(3189) TRAMPOLINE(3190) TRAMPOLINE(3191)
TRAMPOLINE(3192) TRAMPOLINE(3193) TRAMPOLINE(3194) TRAMPOLINE(3195) TRAMPOLINE(3196) TRAMPOLINE(3197) TRAMPOLINE(3198) TRAMPOLINE(3199)
TRAMPOLINE(3200) TRAMPOLINE(3201) TRAMPOLINE(3202) TRAMPOLINE(3203) TRAMPOLINE(3204) TRAMPOLINE(3205) TRAMPOLINE(3206) TRAMPOLINE(3207)
TRAMPOLINE(3208) TRAMPOLINE(3209) TRAMPOLINE(3210) TRAMPOLINE(3211) TRAMPOLINE(3212) TRAMPOLINE(3213) TRAMPOLINE(3214) TRAMPOLINE(3215)
TRAMPOLINE(3216) TRAMPOLINE(3217) TRAMPOLINE(3218) TRAMPOLINE(3219) TRAMPOLINE(3220) TRAMPOLINE(3221) TRAMPOLINE(3222) TRAMPOLINE(3223)
TRAMPOLINE(3224) TRAMPOLINE(3225) TRAMPOLINE(3226) TRAMPOLINE(3227) TRAMPOLINE(3228) TRAMPOLINE(3229) TRAMPOLINE(3230) TRAMPOLINE(3231)
TRAMPOLINE(3232) TRAMPOLINE(3233) TRAMPOLINE(3234) TRAMPOLINE(3235) TRAMPOLINE(3236) TRAMPOLINE(3237) TRAMPOLINE(3238) TRAMPOLINE(3239)
TRAMPOLINE(3240) TRAMPOLINE(3241) TRAMPOLINE(3242) TRAMPOLINE(3243) TRAMPOLINE(3244) TRAMPOLINE(3245) TRAMPOLINE(3246) TRAMPOLINE(3247)
TRAMPOLINE(3248) TRAMPOLINE(3249) TRAMPOLINE(3250) TRAMPOLINE(3251) TRAMPOLINE(3252) TRAMPOLINE(3253) TRAMPOLINE(3254) TRAMPOLINE(3255)
TRAMPOLINE(3256) TRAMPOLINE(3257) TRAMPOLINE(3258) TRAMPOLINE(3259) TRAMPOLINE(3260) TRAMPOLINE(3261) TRAMPOLINE(3262) TRAMPOLINE(3263)
TRAMPOLINE(3264) TRAMPOLINE(3265) TRAMPOLINE(3266) TRAMPOLINE(3267) TRAMPOLINE(3268) TRAMPOLINE(3269) TRAMPOLINE(3270) TRAMPOLINE(3271)
TRAMPOLINE(3272) TRAMPOLINE(3273) TRAMPOLINE(3274) TRAMPOLINE(3275) TRAMPOLINE(3276) TRAMPOLINE(3277) TRAMPOLINE(3278) TRAMPOLINE(3279)
TRAMPOLINE(3280) TRAMPOLINE(3281) TRAMPOLINE(3282) TRAMPOLINE(3283) TRAMPOLINE(3284) TRAMPOLINE(3285) TRAMPOLINE(3286) TRAMPOLINE(3287)
TRAMPOLINE(3288) TRAMPOLINE(3289) TRAMPOLINE(3290) TRAMPOLINE(3291) TRAMPOLINE(3292) TRAMPOLINE(3293) TRAMPOLINE(3294) TRAMPOLINE(3295)
TRAMPOLINE(3296) TRAMPOLINE(3297) TRAMPOLINE(3298) TRAMPOLINE(3299) TRAMPOLINE(3300) TRAMPOLINE(3301) TRAMPOLINE(3302) TRAMPOLINE(3303)
TRAMPOLINE(3304) TRAMPOLINE(3305) TRAMPOLINE(3306) TRAMPOLINE(3307) TRAMPOLINE(3308) TRAMPOLINE(3309) TRAMPOLINE(3310) TRAMPOLINE(3311)
TRAMPOLINE(3312) TRAMPOLINE(3313) TRAMPOLINE(3314) TRAMPOLINE(3315) TRAMPOLINE(3316) TRAMPOLINE(3317) TRAMPOLINE(3318) TRAMPOLINE(3319)
TRAMPOLINE(3320) TRAMPOLINE(3321) TRAMPOLINE(3322) TRAMPOLINE(3323) TRAMPOLINE(3324) TRAMPOLINE(3325) TRAMPOLINE(3326) TRAMPOLINE(3327)
TRAMPOLINE(3328) TRAMPOLINE(3329) TRAMPOLINE(3330) TRAMPOLINE(3331) TRAMPOLINE(3332) TRAMPOLINE(3333) TRAMPOLINE(3334) TRAMPOLINE(3335)
TRAMPOLINE(3336) TRAMPOLINE(3337) TRAMPOLINE(3338) TRAMPOLINE(3339) TRAMPOLINE(3340) TRAMPOLINE(3341) TRAMPOLINE(3342) TRAMPOLINE(3343)
TRAMPOLINE(3344) TRAMPOLINE(3345) TRAMPOLINE(3346) TRAMPOLINE(3347) TRAMPOLINE(3348) TRAMPOLINE(3349) TRAMPOLINE(3350) TRAMPOLINE(3351)
TRAMPOLINE(3352) TRAMPOLINE(3353) TRAMPOLINE(3354) TRAMPOLINE(3355) TRAMPOLINE(3356) TRAMPOLINE(3357) TRAMPOLINE(3358) TRAMPOLINE(3359)
TRAMPOLINE(3360) TRAMPOLINE(3361) TRAMPOLINE(3362) TRAMPOLINE(3363) TRAMPOLINE(3364) TRAMPOLINE(3365) TRAMPOLINE(3366) TRAMPOLINE(3367)
TRAMPOLINE(3368) TRAMPOLINE(3369) TRAMPOLINE(3370) TRAMPOLINE(3371) TRAMPOLINE(3372) TRAMPOLINE(3373) TRAMPOLINE(3374) TRAMPOLINE(3375)
TRAMPOLINE(3376) TRAMPOLINE(3377) TRAMPOLINE(3378) TRAMPOLINE(3379) TRAMPOLINE(3380) TRAMPOLINE(3381) TRAMPOLINE(3382) TRAMPOLINE(3383)
TRAMPOLINE(3384) TRAMPOLINE(3385) TRAMPOLINE(3386) TRAMPOLINE(3387) TRAMPOLINE(3388) TRAMPOLINE(3389) TRAMPOLINE(3390) TRAMPOLINE(3391)
TRAMPOLINE(3392) TRAMPOLINE(3393) TRAMPOLINE(3394) TRAMPOLINE(3395) TRAMPOLINE(3396) TRAMPOLINE(3397) TRAMPOLINE(3398) TRAMPOLINE(3399)
TRAMPOLINE(3400) TRAMPOLINE(3401) TRAMPOLINE(3402) TRAMPOLINE(3403) TRAMPOLINE(3404) TRAMPOLINE(3405) TRAMPOLINE(3406) TRAMPOLINE(3407)
TRAMPOLINE(3408) TRAMPOLINE(3409) TRAMPOLINE(3410) TRAMPOLINE(3411) TRAMPOLINE(3412) TRAMPOLINE(3413) TRAMPOLINE(3414) TRAMPOLINE(3415)
TRAMPOLINE(3416) TRAMPOLINE(3417) TRAMPOLINE(3418) TRAMPOLINE(3419) TRAMPOLINE(3420) TRAMPOLINE(3421) TRAMPOLINE(3422) TRAMPOLINE(3423)
TRAMPOLINE(3424) TRAMPOLINE(3425) TRAMPOLINE(3426) TRAMPOLINE(3427) TRAMPOLINE(3428) TRAMPOLINE(3429) TRAMPOLINE(3430) TRAMPOLINE(3431)
TRAMPOLINE(3432) TRAMPOLINE(3433) TRAMPOLINE(3434) TRAMPOLINE(3435) TRAMPOLINE(3436) TRAMPOLINE(3437) TRAMPOLINE(3438) TRAMPOLINE(3439)
TRAMPOLINE(3440) TRAMPOLINE(3441) TRAMPOLINE(3442) TRAMPOLINE(3443) TRAMPOLINE(3444) TRAMPOLINE(3445) TRAMPOLINE(3446) TRAMPOLINE(3447)
TRAMPOLINE(3448) TRAMPOLINE(3449) TRAMPOLINE(3450) TRAMPOLINE(3451) TRAMPOLINE(3452) TRAMPOLINE(3453) TRAMPOLINE(3454) TRAMPOLINE(3455)
TRAMPOLINE(3456) TRAMPOLINE(3457) TRAMPOLINE(3458) TRAMPOLINE(3459) TRAMPOLINE(3460) TRAMPOLINE(3461) TRAMPOLINE(3462) TRAMPOLINE(3463)
TRAMPOLINE(3464) TRAMPOLINE(3465) TRAMPOLINE(3466) TRAMPOLINE(3467) TRAMPOLINE(3468) TRAMPOLINE(3469) TRAMPOLINE(3470) TRAMPOLINE(3471)
TRAMPOLINE(3472) TRAMPOLINE(3473) TRAMPOLINE(3474) TRAMPOLINE(3475) TRAMPOLINE(3476) TRAMPOLINE(3477) TRAMPOLINE(3478) TRAMPOLINE(3479)
TRAMPOLINE(3480) TRAMPOLINE(3481) TRAMPOLINE(3482) TRAMPOLINE(3483) TRAMPOLINE(3484) TRAMPOLINE(3485) TRAMPOLINE(3486) TRAMPOLINE(3487)
TRAMPOLINE(3488) TRAMPOLINE(3489) TRAMPOLINE(3490) TRAMPOLINE(3491) TRAMPOLINE(3492) TRAMPOLINE(3493) TRAMPOLINE(3494) TRAMPOLINE(3495)
TRAMPOLINE(3496) TRAMPOLINE(3497) TRAMPOLINE(3498) TRAMPOLINE(3499) TRAMPOLINE(3500) TRAMPOLINE(3501) TRAMPOLINE(3502) TRAMPOLINE(3503)
TRAMPOLINE(3504) TRAMPOLINE(3505) TRAMPOLINE(3506) TRAMPOLINE(3507) TRAMPOLINE(3508) TRAMPOLINE(3509) TRAMPOLINE(3510) TRAMPOLINE(3511)
TRAMPOLINE(3512) TRAMPOLINE(3513) TRAMPOLINE(3514) TRAMPOLINE(3515) TRAMPOLINE(3516) TRAMPOLINE(3517) TRAMPOLINE(3518) TRAMPOLINE(3519)
TRAMPOLINE(3520) TRAMPOLINE(3521) TRAMPOLINE(3522) TRAMPOLINE(3523) TRAMPOLINE(3524) TRAMPOLINE(3525) TRAMPOLINE(3526) TRAMPOLINE(3527)
TRAMPOLINE(3528) TRAMPOLINE(3529) TRAMPOLINE(3530) TRAMPOLINE(3531) TRAMPOLINE(3532) TRAMPOLINE(3533) TRAMPOLINE(3534) TRAMPOLINE(3535)
TRAMPOLINE(3536) TRAMPOLINE(3537) TRAMPOLINE(3538) TRAMPOLINE(3539) TRAMPOLINE(3540) TRAMPOLINE(3541) TRAMPOLINE(3542) TRAMPOLINE(3543)
TRAMPOLINE(3544) TRAMPOLINE(3545) TRAMPOLINE(3546) TRAMPOLINE(3547) TRAMPOLINE(3548) TRAMPOLINE(3549) TRAMPOLINE(3550) TRAMPOLINE(3551)
TRAMPOLINE(3552) TRAMPOLINE(3553) TRAMPOLINE(3554) TRAMPOLINE(3555) TRAMPOLINE(3556) TRAMPOLINE(3557) TRAMPOLINE(3558) TRAMPOLINE(3559)
TRAMPOLINE(3560) TRAMPOLINE(3561) TRAMPOLINE(3562) TRAMPOLINE(3563) TRAMPOLINE(3564) TRAMPOLINE(3565) TRAMPOLINE(3566) TRAMPOLINE(3567)
TRAMPOLINE(3568) TRAMPOLINE(3569) TRAMPOLINE(3570) TRAMPOLINE(3571) TRAMPOLINE(3572) TRAMPOLINE(3573) TRAMPOLINE(3574) TRAMPOLINE(3575)
TRAMPOLINE(3576) TRAMPOLINE(3577) TRAMPOLINE(3578) TRAMPOLINE(3579) TRAMPOLINE(3580) TRAMPOLINE(3581) TRAMPOLINE(3582) TRAMPOLINE(3583)
TRAMPOLINE(3584) TRAMPOLINE(3585) TRAMPOLINE(3586) TRAMPOLINE(3587) TRAMPOLINE(3588) TRAMPOLINE(3589) TRAMPOLINE(3590) TRAMPOLINE(3591)
TRAMPOLINE(3592) TRAMPOLINE(3593) TRAMPOLINE(3594) TRAMPOLINE(3595) TRAMPOLINE(3596) TRAMPOLINE(3597) TRAMPOLINE(3598) TRAMPOLINE(3599)
TRAMPOLINE(3600) TRAMPOLINE(3601) TRAMPOLINE(3602) TRAMPOLINE(3603) TRAMPOLINE(3604) TRAMPOLINE(3605) TRAMPOLINE(3606) TRAMPOLINE(3607)
TRAMPOLINE(3608) TRAMPOLINE(3609) TRAMPOLINE(3610) TRAMPOLINE(3611) TRAMPOLINE(3612) TRAMPOLINE(3613) TRAMPOLINE(3614) TRAMPOLINE(3615)
TRAMPOLINE(3616) TRAMPOLINE(3617) TRAMPOLINE(3618) TRAMPOLINE(3619) TRAMPOLINE(3620) TRAMPOLINE(3621) TRAMPOLINE(3622) TRAMPOLINE(3623)
TRAMPOLINE(3624) TRAMPOLINE(3625) TRAMPOLINE(3626) TRAMPOLINE(3627) TRAMPOLINE(3628) TRAMPOLINE(3629) TRAMPOLINE(3630) TRAMPOLINE(3631)
TRAMPOLINE(3632) TRAMPOLINE(3633) TRAMPOLINE(3634) TRAMPOLINE(3635) TRAMPOLINE(3636) TRAMPOLINE(3637) TRAMPOLINE(3638) TRAMPOLINE(3639)
TRAMPOLINE(3640) TRAMPOLINE(3641) TRAMPOLINE(3642) TRAMPOLINE(3643) TRAMPOLINE(3644) TRAMPOLINE(3645) TRAMPOLINE(3646) TRAMPOLINE(3647)
TRAMPOLINE(3648) TRAMPOLINE(3649) TRAMPOLINE(3650) TRAMPOLINE(3651) TRAMPOLINE(3652) TRAMPOLINE(3653) TRAMPOLINE(3654) TRAMPOLINE(3655)
TRAMPOLINE(3656) TRAMPOLINE(3657) TRAMPOLINE(3658) TRAMPOLINE(3659) TRAMPOLINE(3660) TRAMPOLINE(3661) TRAMPOLINE(3662) TRAMPOLINE(3663)
TRAMPOLINE(3664) TRAMPOLINE(3665) TRAMPOLINE(3666) TRAMPOLINE(3667) TRAMPOLINE(3668) TRAMPOLINE(3669) TRAMPOLINE(3670) TRAMPOLINE(3671)
TRAMPOLINE(3672) TRAMPOLINE(3673) TRAMPOLINE(3674) TRAMPOLINE(3675) TRAMPOLINE(3676) TRAMPOLINE(3677) TRAMPOLINE(3678) TRAMPOLINE(3679)
TRAMPOLINE(3680) TRAMPOLINE(3681) TRAMPOLINE(3682) TRAMPOLINE(3683) TRAMPOLINE(3684) TRAMPOLINE(3685) TRAMPOLINE(3686) TRAMPOLINE(3687)
TRAMPOLINE(3688) TRAMPOLINE(3689) TRAMPOLINE(3690) TRAMPOLINE(3691) TRAMPOLINE(3692) TRAMPOLINE(3693) TRAMPOLINE(3694) TRAMPOLINE(3695)
TRAMPOLINE(3696) TRAMPOLINE(3697) TRAMPOLINE(3698) TRAMPOLINE(3699) TRAMPOLINE(3700) TRAMPOLINE(3701) TRAMPOLINE(3702) TRAMPOLINE(3703)
TRAMPOLINE(3704) TRAMPOLINE(3705) TRAMPOLINE(3706) TRAMPOLINE(3707) TRAMPOLINE(3708) TRAMPOLINE(3709) TRAMPOLINE(3710) TRAMPOLINE(3711)
TRAMPOLINE(3712) TRAMPOLINE(3713) TRAMPOLINE(3714) TRAMPOLINE(3715) TRAMPOLINE(3716) TRAMPOLINE(3717) TRAMPOLINE(3718) TRAMPOLINE(3719)
TRAMPOLINE(3720) TRAMPOLINE(3721) TRAMPOLINE(3722) TRAMPOLINE(3723) TRAMPOLINE(3724) TRAMPOLINE(3725) TRAMPOLINE(3726) TRAMPOLINE(3727)
TRAMPOLINE(3728) TRAMPOLINE(3729) TRAMPOLINE(3730) TRAMPOLINE(3731) TRAMPOLINE(3732) TRAMPOLINE(3733) TRAMPOLINE(3734) TRAMPOLINE(3735)
TRAMPOLINE(3736) TRAMPOLINE(3737) TRAMPOLINE(3738) TRAMPOLINE(3739) TRAMPOLINE(3740) TRAMPOLINE(3741) TRAMPOLINE(3742) TRAMPOLINE(3743)
TRAMPOLINE(3744) TRAMPOLINE(3745) TRAMPOLINE(3746) TRAMPOLINE(3747) TRAMPOLINE(3748) TRAMPOLINE(3749) TRAMPOLINE(3750) TRAMPOLINE(3751)
TRAMPOLINE(3752) TRAMPOLINE(3753) TRAMPOLINE(3754) TRAMPOLINE(3755) TRAMPOLINE(3756) TRAMPOLINE(3757) TRAMPOLINE(3758) TRAMPOLINE(3759)
TRAMPOLINE(3760) TRAMPOLINE(3761) TRAMPOLINE(3762) TRAMPOLINE(3763) TRAMPOLINE(3764) TRAMPOLINE(3765) TRAMPOLINE(3766) TRAMPOLINE(3767)
TRAMPOLINE(3768) TRAMPOLINE(3769) TRAMPOLINE(3770) TRAMPOLINE(3771) TRAMPOLINE(3772) TRAMPOLINE(3773) TRAMPOLINE(3774) TRAMPOLINE(3775)
TRAMPOLINE(3776) TRAMPOLINE(3777) TRAMPOLINE(3778) TRAMPOLINE(3779) TRAMPOLINE(3780) TRAMPOLINE(3781) TRAMPOLINE(3782) TRAMPOLINE(3783)
TRAMPOLINE(3784) TRAMPOLINE(3785) TRAMPOLINE(3786) TRAMPOLINE(3787) TRAMPOLINE(3788) TRAMPOLINE(3789) TRAMPOLINE(3790) TRAMPOLINE(3791)
TRAMPOLINE(3792) TRAMPOLINE(3793) TRAMPOLINE(3794) TRAMPOLINE(3795) TRAMPOLINE(3796) TRAMPOLINE(3797) TRAMPOLINE(3798) TRAMPOLINE(3799)
TRAMPOLINE(3800) TRAMPOLINE(3801) TRAMPOLINE(3802) TRAMPOLINE(3803) TRAMPOLINE(3804) TRAMPOLINE(3805) TRAMPOLINE(3806) TRAMPOLINE(3807)
TRAMPOLINE(3808) TRAMPOLINE(3809) TRAMPOLINE(3810) TRAMPOLINE(3811) TRAMPOLINE(3812) TRAMPOLINE(3813) TRAMPOLINE(3814) TRAMPOLINE(3815)
TRAMPOLINE(3816) TRAMPOLINE(3817) TRAMPOLINE(3818) TRAMPOLINE(3819) TRAMPOLINE(3820) TRAMPOLINE(3821) TRAMPOLINE(3822) TRAMPOLINE(3823)
TRAMPOLINE(3824) TRAMPOLINE(3825) TRAMPOLINE(3826) TRAMPOLINE(3827) TRAMPOLINE(3828) TRAMPOLINE(3829) TRAMPOLINE(3830) TRAMPOLINE(3831)
TRAMPOLINE(3832) TRAMPOLINE(3833) TRAMPOLINE(3834) TRAMPOLINE(3835) TRAMPOLINE(3836) TRAMPOLINE(3837) TRAMPOLINE(3838) TRAMPOLINE(3839)
TRAMPOLINE(3840) TRAMPOLINE(3841) TRAMPOLINE(3842) TRAMPOLINE(3843) TRAMPOLINE(3844) TRAMPOLINE(3845) TRAMPOLINE(3846) TRAMPOLINE(3847)
TRAMPOLINE(3848) TRAMPOLINE(3849) TRAMPOLINE(3850) TRAMPOLINE(3851) TRAMPOLINE(3852) TRAMPOLINE(3853) TRAMPOLINE(3854) TRAMPOLINE(3855)
TRAMPOLINE(3856) TRAMPOLINE(3857) TRAMPOLINE(3858) TRAMPOLINE(3859) TRAMPOLINE(3860) TRAMPOLINE(3861) TRAMPOLINE(3862) TRAMPOLINE(3863)
TRAMPOLINE(3864) TRAMPOLINE(3865) TRAMPOLINE(3866) TRAMPOLINE(3867) TRAMPOLINE(3868) TRAMPOLINE(3869) TRAMPOLINE(3870) TRAMPOLINE(3871)
TRAMPOLINE(3872) TRAMPOLINE(3873) TRAMPOLINE(3874) TRAMPOLINE(3875) TRAMPOLINE(3876) TRAMPOLINE(3877) TRAMPOLINE(3878) TRAMPOLINE(3879)
TRAMPOLINE(3880) TRAMPOLINE(3881) TRAMPOLINE(3882) TRAMPOLINE(3883) TRAMPOLINE(3884) TRAMPOLINE(3885) TRAMPOLINE(3886) TRAMPOLINE(3887)
TRAMPOLINE(3888) TRAMPOLINE(3889) TRAMPOLINE(3890) TRAMPOLINE(3891) TRAMPOLINE(3892) TRAMPOLINE(3893) TRAMPOLINE(3894) TRAMPOLINE(3895)
TRAMPOLINE(3896) TRAMPOLINE(3897) TRAMPOLINE(3898) TRAMPOLINE(3899) TRAMPOLINE(3900) TRAMPOLINE(3901) TRAMPOLINE(3902) TRAMPOLINE(3903)
TRAMPOLINE(3904) TRAMPOLINE(3905) TRAMPOLINE(3906) TRAMPOLINE(3907) TRAMPOLINE(3908) TRAMPOLINE(3909) TRAMPOLINE(3910) TRAMPOLINE(3911)
TRAMPOLINE(3912) TRAMPOLINE(3913) TRAMPOLINE(3914) TRAMPOLINE(3915) TRAMPOLINE(3916) TRAMPOLINE(3917) TRAMPOLINE(3918) TRAMPOLINE(3919)
TRAMPOLINE(3920) TRAMPOLINE(3921) TRAMPOLINE(3922) TRAMPOLINE(3923) TRAMPOLINE(3924) TRAMPOLINE(3925) TRAMPOLINE(3926) TRAMPOLINE(3927)
TRAMPOLINE(3928) TRAMPOLINE(3929) TRAMPOLINE(3930) TRAMPOLINE(3931) TRAMPOLINE(3932) TRAMPOLINE(3933) TRAMPOLINE(3934) TRAMPOLINE(3935)
TRAMPOLINE(3936) TRAMPOLINE(3937) TRAMPOLINE(3938) TRAMPOLINE(3939) TRAMPOLINE(3940) TRAMPOLINE(3941) TRAMPOLINE(3942) TRAMPOLINE(3943)
TRAMPOLINE(3944) TRAMPOLINE(3945) TRAMPOLINE(3946) TRAMPOLINE(3947) TRAMPOLINE(3948) TRAMPOLINE(3949) TRAMPOLINE(3950) TRAMPOLINE(3951)
TRAMPOLINE(3952) TRAMPOLINE(3953) TRAMPOLINE(3954) TRAMPOLINE(3955) TRAMPOLINE(3956) TRAMPOLINE(3957) TRAMPOLINE(3958) TRAMPOLINE(3959)
TRAMPOLINE(3960) TRAMPOLINE(3961) TRAMPOLINE(3962) TRAMPOLINE(3963) TRAMPOLINE(3964) TRAMPOLINE(3965) TRAMPOLINE(3966) TRAMPOLINE(3967)
TRAMPOLINE(3968) TRAMPOLINE(3969) TRAMPOLINE(3970) TRAMPOLINE(3971) TRAMPOLINE(3972) TRAMPOLINE(3973) TRAMPOLINE(3974) TRAMPOLINE(3975)
TRAMPOLINE(3976) TRAMPOLINE(3977) TRAMPOLINE(3978) TRAMPOLINE(3979) TRAMPOLINE(3980) TRAMPOLINE(3981) TRAMPOLINE(3982) TRAMPOLINE(3983)
TRAMPOLINE(3984) TRAMPOLINE(3985) TRAMPOLINE(3986) TRAMPOLINE(3987) TRAMPOLINE(3988) TRAMPOLINE(3989) TRAMPOLINE(3990) TRAMPOLINE(3991)
TRAMPOLINE(3992) TRAMPOLINE(3993) TRAMPOLINE(3994) TRAMPOLINE(3995) TRAMPOLINE(3996) TRAMPOLINE(3997) TRAMPOLINE(3998) TRAMPOLINE(3999)
TRAMPOLINE(4000) TRAMPOLINE(4001) TRAMPOLINE(4002) TRAMPOLINE(4003) TRAMPOLINE(4004) TRAMPOLINE(4005) TRAMPOLINE(4006) TRAMPOLINE(4007)
TRAMPOLINE(4008) TRAMPOLINE(4009) TRAMPOLINE(4010) TRAMPOLINE(4011) TRAMPOLINE(4012) TRAMPOLINE(4013) TRAMPOLINE(4014) TRAMPOLINE(4015)
TRAMPOLINE(4016) TRAMPOLINE(4017) TRAMPOLINE(4018) TRAMPOLINE(4019) TRAMPOLINE(4020) TRAMPOLINE(4021) TRAMPOLINE(4022) TRAMPOLINE(4023)
TRAMPOLINE(4024) TRAMPOLINE(4025) TRAMPOLINE(4026) TRAMPOLINE(4027) TRAMPOLINE(4028) TRAMPOLINE(4029) TRAMPOLINE(4030) TRAMPOLINE(4031)
TRAMPOLINE(4032) TRAMPOLINE(4033) TRAMPOLINE(4034) TRAMPOLINE(4035) TRAMPOLINE(4036) TRAMPOLINE(4037) TRAMPOLINE(4038) TRAMPOLINE(4039)
TRAMPOLINE(4040) TRAMPOLINE(4041) TRAMPOLINE(4042) TRAMPOLINE(4043) TRAMPOLINE(4044) TRAMPOLINE(4045) TRAMPOLINE(4046) TRAMPOLINE(4047)
TRAMPOLINE(4048) TRAMPOLINE(4049) TRAMPOLINE(4050) TRAMPOLINE(4051) TRAMPOLINE(4052) TRAMPOLINE(4053) TRAMPOLINE(4054) TRAMPOLINE(4055)
TRAMPOLINE(4056) TRAMPOLINE(4057) TRAMPOLINE(4058) TRAMPOLINE(4059) TRAMPOLINE(4060) TRAMPOLINE(4061) TRAMPOLINE(4062) TRAMPOLINE(4063)
TRAMPOLINE(4064) TRAMPOLINE(4065) TRAMPOLINE(4066) TRAMPOLINE(4067) TRAMPOLINE(4068) TRAMPOLINE(4069) TRAMPOLINE(4070) TRAMPOLINE(4071)
TRAMPOLINE(4072) TRAMPOLINE(4073) TRAMPOLINE(4074) TRAMPOLINE(4075) TRAMPOLINE(4076) TRAMPOLINE(4077) TRAMPOLINE(4078) TRAMPOLINE(4079)
TRAMPOLINE(4080) TRAMPOLINE(4081) TRAMPOLINE(4082) TRAMPOLINE(4083) TRAMPOLINE(4084) TRAMPOLINE(4085) TRAMPOLINE(4086) TRAMPOLINE(4087)
TRAMPOLINE(4088) TRAMPOLINE(4089) TRAMPOLINE(4090) TRAMPOLINE(4091) TRAMPOLINE(4092) TRAMPOLINE(4093) TRAMPOLINE(4094) TRAMPOLINE(4095)
static const guest_fn k_tramps[TRAMP_POOL] = {
    tramp_0, tramp_1, tramp_2, tramp_3, tramp_4, tramp_5, tramp_6, tramp_7,
    tramp_8, tramp_9, tramp_10, tramp_11, tramp_12, tramp_13, tramp_14, tramp_15,
    tramp_16, tramp_17, tramp_18, tramp_19, tramp_20, tramp_21, tramp_22, tramp_23,
    tramp_24, tramp_25, tramp_26, tramp_27, tramp_28, tramp_29, tramp_30, tramp_31,
    tramp_32, tramp_33, tramp_34, tramp_35, tramp_36, tramp_37, tramp_38, tramp_39,
    tramp_40, tramp_41, tramp_42, tramp_43, tramp_44, tramp_45, tramp_46, tramp_47,
    tramp_48, tramp_49, tramp_50, tramp_51, tramp_52, tramp_53, tramp_54, tramp_55,
    tramp_56, tramp_57, tramp_58, tramp_59, tramp_60, tramp_61, tramp_62, tramp_63,
    tramp_64, tramp_65, tramp_66, tramp_67, tramp_68, tramp_69, tramp_70, tramp_71,
    tramp_72, tramp_73, tramp_74, tramp_75, tramp_76, tramp_77, tramp_78, tramp_79,
    tramp_80, tramp_81, tramp_82, tramp_83, tramp_84, tramp_85, tramp_86, tramp_87,
    tramp_88, tramp_89, tramp_90, tramp_91, tramp_92, tramp_93, tramp_94, tramp_95,
    tramp_96, tramp_97, tramp_98, tramp_99, tramp_100, tramp_101, tramp_102, tramp_103,
    tramp_104, tramp_105, tramp_106, tramp_107, tramp_108, tramp_109, tramp_110, tramp_111,
    tramp_112, tramp_113, tramp_114, tramp_115, tramp_116, tramp_117, tramp_118, tramp_119,
    tramp_120, tramp_121, tramp_122, tramp_123, tramp_124, tramp_125, tramp_126, tramp_127,
    tramp_128, tramp_129, tramp_130, tramp_131, tramp_132, tramp_133, tramp_134, tramp_135,
    tramp_136, tramp_137, tramp_138, tramp_139, tramp_140, tramp_141, tramp_142, tramp_143,
    tramp_144, tramp_145, tramp_146, tramp_147, tramp_148, tramp_149, tramp_150, tramp_151,
    tramp_152, tramp_153, tramp_154, tramp_155, tramp_156, tramp_157, tramp_158, tramp_159,
    tramp_160, tramp_161, tramp_162, tramp_163, tramp_164, tramp_165, tramp_166, tramp_167,
    tramp_168, tramp_169, tramp_170, tramp_171, tramp_172, tramp_173, tramp_174, tramp_175,
    tramp_176, tramp_177, tramp_178, tramp_179, tramp_180, tramp_181, tramp_182, tramp_183,
    tramp_184, tramp_185, tramp_186, tramp_187, tramp_188, tramp_189, tramp_190, tramp_191,
    tramp_192, tramp_193, tramp_194, tramp_195, tramp_196, tramp_197, tramp_198, tramp_199,
    tramp_200, tramp_201, tramp_202, tramp_203, tramp_204, tramp_205, tramp_206, tramp_207,
    tramp_208, tramp_209, tramp_210, tramp_211, tramp_212, tramp_213, tramp_214, tramp_215,
    tramp_216, tramp_217, tramp_218, tramp_219, tramp_220, tramp_221, tramp_222, tramp_223,
    tramp_224, tramp_225, tramp_226, tramp_227, tramp_228, tramp_229, tramp_230, tramp_231,
    tramp_232, tramp_233, tramp_234, tramp_235, tramp_236, tramp_237, tramp_238, tramp_239,
    tramp_240, tramp_241, tramp_242, tramp_243, tramp_244, tramp_245, tramp_246, tramp_247,
    tramp_248, tramp_249, tramp_250, tramp_251, tramp_252, tramp_253, tramp_254, tramp_255,
    tramp_256, tramp_257, tramp_258, tramp_259, tramp_260, tramp_261, tramp_262, tramp_263,
    tramp_264, tramp_265, tramp_266, tramp_267, tramp_268, tramp_269, tramp_270, tramp_271,
    tramp_272, tramp_273, tramp_274, tramp_275, tramp_276, tramp_277, tramp_278, tramp_279,
    tramp_280, tramp_281, tramp_282, tramp_283, tramp_284, tramp_285, tramp_286, tramp_287,
    tramp_288, tramp_289, tramp_290, tramp_291, tramp_292, tramp_293, tramp_294, tramp_295,
    tramp_296, tramp_297, tramp_298, tramp_299, tramp_300, tramp_301, tramp_302, tramp_303,
    tramp_304, tramp_305, tramp_306, tramp_307, tramp_308, tramp_309, tramp_310, tramp_311,
    tramp_312, tramp_313, tramp_314, tramp_315, tramp_316, tramp_317, tramp_318, tramp_319,
    tramp_320, tramp_321, tramp_322, tramp_323, tramp_324, tramp_325, tramp_326, tramp_327,
    tramp_328, tramp_329, tramp_330, tramp_331, tramp_332, tramp_333, tramp_334, tramp_335,
    tramp_336, tramp_337, tramp_338, tramp_339, tramp_340, tramp_341, tramp_342, tramp_343,
    tramp_344, tramp_345, tramp_346, tramp_347, tramp_348, tramp_349, tramp_350, tramp_351,
    tramp_352, tramp_353, tramp_354, tramp_355, tramp_356, tramp_357, tramp_358, tramp_359,
    tramp_360, tramp_361, tramp_362, tramp_363, tramp_364, tramp_365, tramp_366, tramp_367,
    tramp_368, tramp_369, tramp_370, tramp_371, tramp_372, tramp_373, tramp_374, tramp_375,
    tramp_376, tramp_377, tramp_378, tramp_379, tramp_380, tramp_381, tramp_382, tramp_383,
    tramp_384, tramp_385, tramp_386, tramp_387, tramp_388, tramp_389, tramp_390, tramp_391,
    tramp_392, tramp_393, tramp_394, tramp_395, tramp_396, tramp_397, tramp_398, tramp_399,
    tramp_400, tramp_401, tramp_402, tramp_403, tramp_404, tramp_405, tramp_406, tramp_407,
    tramp_408, tramp_409, tramp_410, tramp_411, tramp_412, tramp_413, tramp_414, tramp_415,
    tramp_416, tramp_417, tramp_418, tramp_419, tramp_420, tramp_421, tramp_422, tramp_423,
    tramp_424, tramp_425, tramp_426, tramp_427, tramp_428, tramp_429, tramp_430, tramp_431,
    tramp_432, tramp_433, tramp_434, tramp_435, tramp_436, tramp_437, tramp_438, tramp_439,
    tramp_440, tramp_441, tramp_442, tramp_443, tramp_444, tramp_445, tramp_446, tramp_447,
    tramp_448, tramp_449, tramp_450, tramp_451, tramp_452, tramp_453, tramp_454, tramp_455,
    tramp_456, tramp_457, tramp_458, tramp_459, tramp_460, tramp_461, tramp_462, tramp_463,
    tramp_464, tramp_465, tramp_466, tramp_467, tramp_468, tramp_469, tramp_470, tramp_471,
    tramp_472, tramp_473, tramp_474, tramp_475, tramp_476, tramp_477, tramp_478, tramp_479,
    tramp_480, tramp_481, tramp_482, tramp_483, tramp_484, tramp_485, tramp_486, tramp_487,
    tramp_488, tramp_489, tramp_490, tramp_491, tramp_492, tramp_493, tramp_494, tramp_495,
    tramp_496, tramp_497, tramp_498, tramp_499, tramp_500, tramp_501, tramp_502, tramp_503,
    tramp_504, tramp_505, tramp_506, tramp_507, tramp_508, tramp_509, tramp_510, tramp_511,
    tramp_512, tramp_513, tramp_514, tramp_515, tramp_516, tramp_517, tramp_518, tramp_519,
    tramp_520, tramp_521, tramp_522, tramp_523, tramp_524, tramp_525, tramp_526, tramp_527,
    tramp_528, tramp_529, tramp_530, tramp_531, tramp_532, tramp_533, tramp_534, tramp_535,
    tramp_536, tramp_537, tramp_538, tramp_539, tramp_540, tramp_541, tramp_542, tramp_543,
    tramp_544, tramp_545, tramp_546, tramp_547, tramp_548, tramp_549, tramp_550, tramp_551,
    tramp_552, tramp_553, tramp_554, tramp_555, tramp_556, tramp_557, tramp_558, tramp_559,
    tramp_560, tramp_561, tramp_562, tramp_563, tramp_564, tramp_565, tramp_566, tramp_567,
    tramp_568, tramp_569, tramp_570, tramp_571, tramp_572, tramp_573, tramp_574, tramp_575,
    tramp_576, tramp_577, tramp_578, tramp_579, tramp_580, tramp_581, tramp_582, tramp_583,
    tramp_584, tramp_585, tramp_586, tramp_587, tramp_588, tramp_589, tramp_590, tramp_591,
    tramp_592, tramp_593, tramp_594, tramp_595, tramp_596, tramp_597, tramp_598, tramp_599,
    tramp_600, tramp_601, tramp_602, tramp_603, tramp_604, tramp_605, tramp_606, tramp_607,
    tramp_608, tramp_609, tramp_610, tramp_611, tramp_612, tramp_613, tramp_614, tramp_615,
    tramp_616, tramp_617, tramp_618, tramp_619, tramp_620, tramp_621, tramp_622, tramp_623,
    tramp_624, tramp_625, tramp_626, tramp_627, tramp_628, tramp_629, tramp_630, tramp_631,
    tramp_632, tramp_633, tramp_634, tramp_635, tramp_636, tramp_637, tramp_638, tramp_639,
    tramp_640, tramp_641, tramp_642, tramp_643, tramp_644, tramp_645, tramp_646, tramp_647,
    tramp_648, tramp_649, tramp_650, tramp_651, tramp_652, tramp_653, tramp_654, tramp_655,
    tramp_656, tramp_657, tramp_658, tramp_659, tramp_660, tramp_661, tramp_662, tramp_663,
    tramp_664, tramp_665, tramp_666, tramp_667, tramp_668, tramp_669, tramp_670, tramp_671,
    tramp_672, tramp_673, tramp_674, tramp_675, tramp_676, tramp_677, tramp_678, tramp_679,
    tramp_680, tramp_681, tramp_682, tramp_683, tramp_684, tramp_685, tramp_686, tramp_687,
    tramp_688, tramp_689, tramp_690, tramp_691, tramp_692, tramp_693, tramp_694, tramp_695,
    tramp_696, tramp_697, tramp_698, tramp_699, tramp_700, tramp_701, tramp_702, tramp_703,
    tramp_704, tramp_705, tramp_706, tramp_707, tramp_708, tramp_709, tramp_710, tramp_711,
    tramp_712, tramp_713, tramp_714, tramp_715, tramp_716, tramp_717, tramp_718, tramp_719,
    tramp_720, tramp_721, tramp_722, tramp_723, tramp_724, tramp_725, tramp_726, tramp_727,
    tramp_728, tramp_729, tramp_730, tramp_731, tramp_732, tramp_733, tramp_734, tramp_735,
    tramp_736, tramp_737, tramp_738, tramp_739, tramp_740, tramp_741, tramp_742, tramp_743,
    tramp_744, tramp_745, tramp_746, tramp_747, tramp_748, tramp_749, tramp_750, tramp_751,
    tramp_752, tramp_753, tramp_754, tramp_755, tramp_756, tramp_757, tramp_758, tramp_759,
    tramp_760, tramp_761, tramp_762, tramp_763, tramp_764, tramp_765, tramp_766, tramp_767,
    tramp_768, tramp_769, tramp_770, tramp_771, tramp_772, tramp_773, tramp_774, tramp_775,
    tramp_776, tramp_777, tramp_778, tramp_779, tramp_780, tramp_781, tramp_782, tramp_783,
    tramp_784, tramp_785, tramp_786, tramp_787, tramp_788, tramp_789, tramp_790, tramp_791,
    tramp_792, tramp_793, tramp_794, tramp_795, tramp_796, tramp_797, tramp_798, tramp_799,
    tramp_800, tramp_801, tramp_802, tramp_803, tramp_804, tramp_805, tramp_806, tramp_807,
    tramp_808, tramp_809, tramp_810, tramp_811, tramp_812, tramp_813, tramp_814, tramp_815,
    tramp_816, tramp_817, tramp_818, tramp_819, tramp_820, tramp_821, tramp_822, tramp_823,
    tramp_824, tramp_825, tramp_826, tramp_827, tramp_828, tramp_829, tramp_830, tramp_831,
    tramp_832, tramp_833, tramp_834, tramp_835, tramp_836, tramp_837, tramp_838, tramp_839,
    tramp_840, tramp_841, tramp_842, tramp_843, tramp_844, tramp_845, tramp_846, tramp_847,
    tramp_848, tramp_849, tramp_850, tramp_851, tramp_852, tramp_853, tramp_854, tramp_855,
    tramp_856, tramp_857, tramp_858, tramp_859, tramp_860, tramp_861, tramp_862, tramp_863,
    tramp_864, tramp_865, tramp_866, tramp_867, tramp_868, tramp_869, tramp_870, tramp_871,
    tramp_872, tramp_873, tramp_874, tramp_875, tramp_876, tramp_877, tramp_878, tramp_879,
    tramp_880, tramp_881, tramp_882, tramp_883, tramp_884, tramp_885, tramp_886, tramp_887,
    tramp_888, tramp_889, tramp_890, tramp_891, tramp_892, tramp_893, tramp_894, tramp_895,
    tramp_896, tramp_897, tramp_898, tramp_899, tramp_900, tramp_901, tramp_902, tramp_903,
    tramp_904, tramp_905, tramp_906, tramp_907, tramp_908, tramp_909, tramp_910, tramp_911,
    tramp_912, tramp_913, tramp_914, tramp_915, tramp_916, tramp_917, tramp_918, tramp_919,
    tramp_920, tramp_921, tramp_922, tramp_923, tramp_924, tramp_925, tramp_926, tramp_927,
    tramp_928, tramp_929, tramp_930, tramp_931, tramp_932, tramp_933, tramp_934, tramp_935,
    tramp_936, tramp_937, tramp_938, tramp_939, tramp_940, tramp_941, tramp_942, tramp_943,
    tramp_944, tramp_945, tramp_946, tramp_947, tramp_948, tramp_949, tramp_950, tramp_951,
    tramp_952, tramp_953, tramp_954, tramp_955, tramp_956, tramp_957, tramp_958, tramp_959,
    tramp_960, tramp_961, tramp_962, tramp_963, tramp_964, tramp_965, tramp_966, tramp_967,
    tramp_968, tramp_969, tramp_970, tramp_971, tramp_972, tramp_973, tramp_974, tramp_975,
    tramp_976, tramp_977, tramp_978, tramp_979, tramp_980, tramp_981, tramp_982, tramp_983,
    tramp_984, tramp_985, tramp_986, tramp_987, tramp_988, tramp_989, tramp_990, tramp_991,
    tramp_992, tramp_993, tramp_994, tramp_995, tramp_996, tramp_997, tramp_998, tramp_999,
    tramp_1000, tramp_1001, tramp_1002, tramp_1003, tramp_1004, tramp_1005, tramp_1006, tramp_1007,
    tramp_1008, tramp_1009, tramp_1010, tramp_1011, tramp_1012, tramp_1013, tramp_1014, tramp_1015,
    tramp_1016, tramp_1017, tramp_1018, tramp_1019, tramp_1020, tramp_1021, tramp_1022, tramp_1023,
    tramp_1024, tramp_1025, tramp_1026, tramp_1027, tramp_1028, tramp_1029, tramp_1030, tramp_1031,
    tramp_1032, tramp_1033, tramp_1034, tramp_1035, tramp_1036, tramp_1037, tramp_1038, tramp_1039,
    tramp_1040, tramp_1041, tramp_1042, tramp_1043, tramp_1044, tramp_1045, tramp_1046, tramp_1047,
    tramp_1048, tramp_1049, tramp_1050, tramp_1051, tramp_1052, tramp_1053, tramp_1054, tramp_1055,
    tramp_1056, tramp_1057, tramp_1058, tramp_1059, tramp_1060, tramp_1061, tramp_1062, tramp_1063,
    tramp_1064, tramp_1065, tramp_1066, tramp_1067, tramp_1068, tramp_1069, tramp_1070, tramp_1071,
    tramp_1072, tramp_1073, tramp_1074, tramp_1075, tramp_1076, tramp_1077, tramp_1078, tramp_1079,
    tramp_1080, tramp_1081, tramp_1082, tramp_1083, tramp_1084, tramp_1085, tramp_1086, tramp_1087,
    tramp_1088, tramp_1089, tramp_1090, tramp_1091, tramp_1092, tramp_1093, tramp_1094, tramp_1095,
    tramp_1096, tramp_1097, tramp_1098, tramp_1099, tramp_1100, tramp_1101, tramp_1102, tramp_1103,
    tramp_1104, tramp_1105, tramp_1106, tramp_1107, tramp_1108, tramp_1109, tramp_1110, tramp_1111,
    tramp_1112, tramp_1113, tramp_1114, tramp_1115, tramp_1116, tramp_1117, tramp_1118, tramp_1119,
    tramp_1120, tramp_1121, tramp_1122, tramp_1123, tramp_1124, tramp_1125, tramp_1126, tramp_1127,
    tramp_1128, tramp_1129, tramp_1130, tramp_1131, tramp_1132, tramp_1133, tramp_1134, tramp_1135,
    tramp_1136, tramp_1137, tramp_1138, tramp_1139, tramp_1140, tramp_1141, tramp_1142, tramp_1143,
    tramp_1144, tramp_1145, tramp_1146, tramp_1147, tramp_1148, tramp_1149, tramp_1150, tramp_1151,
    tramp_1152, tramp_1153, tramp_1154, tramp_1155, tramp_1156, tramp_1157, tramp_1158, tramp_1159,
    tramp_1160, tramp_1161, tramp_1162, tramp_1163, tramp_1164, tramp_1165, tramp_1166, tramp_1167,
    tramp_1168, tramp_1169, tramp_1170, tramp_1171, tramp_1172, tramp_1173, tramp_1174, tramp_1175,
    tramp_1176, tramp_1177, tramp_1178, tramp_1179, tramp_1180, tramp_1181, tramp_1182, tramp_1183,
    tramp_1184, tramp_1185, tramp_1186, tramp_1187, tramp_1188, tramp_1189, tramp_1190, tramp_1191,
    tramp_1192, tramp_1193, tramp_1194, tramp_1195, tramp_1196, tramp_1197, tramp_1198, tramp_1199,
    tramp_1200, tramp_1201, tramp_1202, tramp_1203, tramp_1204, tramp_1205, tramp_1206, tramp_1207,
    tramp_1208, tramp_1209, tramp_1210, tramp_1211, tramp_1212, tramp_1213, tramp_1214, tramp_1215,
    tramp_1216, tramp_1217, tramp_1218, tramp_1219, tramp_1220, tramp_1221, tramp_1222, tramp_1223,
    tramp_1224, tramp_1225, tramp_1226, tramp_1227, tramp_1228, tramp_1229, tramp_1230, tramp_1231,
    tramp_1232, tramp_1233, tramp_1234, tramp_1235, tramp_1236, tramp_1237, tramp_1238, tramp_1239,
    tramp_1240, tramp_1241, tramp_1242, tramp_1243, tramp_1244, tramp_1245, tramp_1246, tramp_1247,
    tramp_1248, tramp_1249, tramp_1250, tramp_1251, tramp_1252, tramp_1253, tramp_1254, tramp_1255,
    tramp_1256, tramp_1257, tramp_1258, tramp_1259, tramp_1260, tramp_1261, tramp_1262, tramp_1263,
    tramp_1264, tramp_1265, tramp_1266, tramp_1267, tramp_1268, tramp_1269, tramp_1270, tramp_1271,
    tramp_1272, tramp_1273, tramp_1274, tramp_1275, tramp_1276, tramp_1277, tramp_1278, tramp_1279,
    tramp_1280, tramp_1281, tramp_1282, tramp_1283, tramp_1284, tramp_1285, tramp_1286, tramp_1287,
    tramp_1288, tramp_1289, tramp_1290, tramp_1291, tramp_1292, tramp_1293, tramp_1294, tramp_1295,
    tramp_1296, tramp_1297, tramp_1298, tramp_1299, tramp_1300, tramp_1301, tramp_1302, tramp_1303,
    tramp_1304, tramp_1305, tramp_1306, tramp_1307, tramp_1308, tramp_1309, tramp_1310, tramp_1311,
    tramp_1312, tramp_1313, tramp_1314, tramp_1315, tramp_1316, tramp_1317, tramp_1318, tramp_1319,
    tramp_1320, tramp_1321, tramp_1322, tramp_1323, tramp_1324, tramp_1325, tramp_1326, tramp_1327,
    tramp_1328, tramp_1329, tramp_1330, tramp_1331, tramp_1332, tramp_1333, tramp_1334, tramp_1335,
    tramp_1336, tramp_1337, tramp_1338, tramp_1339, tramp_1340, tramp_1341, tramp_1342, tramp_1343,
    tramp_1344, tramp_1345, tramp_1346, tramp_1347, tramp_1348, tramp_1349, tramp_1350, tramp_1351,
    tramp_1352, tramp_1353, tramp_1354, tramp_1355, tramp_1356, tramp_1357, tramp_1358, tramp_1359,
    tramp_1360, tramp_1361, tramp_1362, tramp_1363, tramp_1364, tramp_1365, tramp_1366, tramp_1367,
    tramp_1368, tramp_1369, tramp_1370, tramp_1371, tramp_1372, tramp_1373, tramp_1374, tramp_1375,
    tramp_1376, tramp_1377, tramp_1378, tramp_1379, tramp_1380, tramp_1381, tramp_1382, tramp_1383,
    tramp_1384, tramp_1385, tramp_1386, tramp_1387, tramp_1388, tramp_1389, tramp_1390, tramp_1391,
    tramp_1392, tramp_1393, tramp_1394, tramp_1395, tramp_1396, tramp_1397, tramp_1398, tramp_1399,
    tramp_1400, tramp_1401, tramp_1402, tramp_1403, tramp_1404, tramp_1405, tramp_1406, tramp_1407,
    tramp_1408, tramp_1409, tramp_1410, tramp_1411, tramp_1412, tramp_1413, tramp_1414, tramp_1415,
    tramp_1416, tramp_1417, tramp_1418, tramp_1419, tramp_1420, tramp_1421, tramp_1422, tramp_1423,
    tramp_1424, tramp_1425, tramp_1426, tramp_1427, tramp_1428, tramp_1429, tramp_1430, tramp_1431,
    tramp_1432, tramp_1433, tramp_1434, tramp_1435, tramp_1436, tramp_1437, tramp_1438, tramp_1439,
    tramp_1440, tramp_1441, tramp_1442, tramp_1443, tramp_1444, tramp_1445, tramp_1446, tramp_1447,
    tramp_1448, tramp_1449, tramp_1450, tramp_1451, tramp_1452, tramp_1453, tramp_1454, tramp_1455,
    tramp_1456, tramp_1457, tramp_1458, tramp_1459, tramp_1460, tramp_1461, tramp_1462, tramp_1463,
    tramp_1464, tramp_1465, tramp_1466, tramp_1467, tramp_1468, tramp_1469, tramp_1470, tramp_1471,
    tramp_1472, tramp_1473, tramp_1474, tramp_1475, tramp_1476, tramp_1477, tramp_1478, tramp_1479,
    tramp_1480, tramp_1481, tramp_1482, tramp_1483, tramp_1484, tramp_1485, tramp_1486, tramp_1487,
    tramp_1488, tramp_1489, tramp_1490, tramp_1491, tramp_1492, tramp_1493, tramp_1494, tramp_1495,
    tramp_1496, tramp_1497, tramp_1498, tramp_1499, tramp_1500, tramp_1501, tramp_1502, tramp_1503,
    tramp_1504, tramp_1505, tramp_1506, tramp_1507, tramp_1508, tramp_1509, tramp_1510, tramp_1511,
    tramp_1512, tramp_1513, tramp_1514, tramp_1515, tramp_1516, tramp_1517, tramp_1518, tramp_1519,
    tramp_1520, tramp_1521, tramp_1522, tramp_1523, tramp_1524, tramp_1525, tramp_1526, tramp_1527,
    tramp_1528, tramp_1529, tramp_1530, tramp_1531, tramp_1532, tramp_1533, tramp_1534, tramp_1535,
    tramp_1536, tramp_1537, tramp_1538, tramp_1539, tramp_1540, tramp_1541, tramp_1542, tramp_1543,
    tramp_1544, tramp_1545, tramp_1546, tramp_1547, tramp_1548, tramp_1549, tramp_1550, tramp_1551,
    tramp_1552, tramp_1553, tramp_1554, tramp_1555, tramp_1556, tramp_1557, tramp_1558, tramp_1559,
    tramp_1560, tramp_1561, tramp_1562, tramp_1563, tramp_1564, tramp_1565, tramp_1566, tramp_1567,
    tramp_1568, tramp_1569, tramp_1570, tramp_1571, tramp_1572, tramp_1573, tramp_1574, tramp_1575,
    tramp_1576, tramp_1577, tramp_1578, tramp_1579, tramp_1580, tramp_1581, tramp_1582, tramp_1583,
    tramp_1584, tramp_1585, tramp_1586, tramp_1587, tramp_1588, tramp_1589, tramp_1590, tramp_1591,
    tramp_1592, tramp_1593, tramp_1594, tramp_1595, tramp_1596, tramp_1597, tramp_1598, tramp_1599,
    tramp_1600, tramp_1601, tramp_1602, tramp_1603, tramp_1604, tramp_1605, tramp_1606, tramp_1607,
    tramp_1608, tramp_1609, tramp_1610, tramp_1611, tramp_1612, tramp_1613, tramp_1614, tramp_1615,
    tramp_1616, tramp_1617, tramp_1618, tramp_1619, tramp_1620, tramp_1621, tramp_1622, tramp_1623,
    tramp_1624, tramp_1625, tramp_1626, tramp_1627, tramp_1628, tramp_1629, tramp_1630, tramp_1631,
    tramp_1632, tramp_1633, tramp_1634, tramp_1635, tramp_1636, tramp_1637, tramp_1638, tramp_1639,
    tramp_1640, tramp_1641, tramp_1642, tramp_1643, tramp_1644, tramp_1645, tramp_1646, tramp_1647,
    tramp_1648, tramp_1649, tramp_1650, tramp_1651, tramp_1652, tramp_1653, tramp_1654, tramp_1655,
    tramp_1656, tramp_1657, tramp_1658, tramp_1659, tramp_1660, tramp_1661, tramp_1662, tramp_1663,
    tramp_1664, tramp_1665, tramp_1666, tramp_1667, tramp_1668, tramp_1669, tramp_1670, tramp_1671,
    tramp_1672, tramp_1673, tramp_1674, tramp_1675, tramp_1676, tramp_1677, tramp_1678, tramp_1679,
    tramp_1680, tramp_1681, tramp_1682, tramp_1683, tramp_1684, tramp_1685, tramp_1686, tramp_1687,
    tramp_1688, tramp_1689, tramp_1690, tramp_1691, tramp_1692, tramp_1693, tramp_1694, tramp_1695,
    tramp_1696, tramp_1697, tramp_1698, tramp_1699, tramp_1700, tramp_1701, tramp_1702, tramp_1703,
    tramp_1704, tramp_1705, tramp_1706, tramp_1707, tramp_1708, tramp_1709, tramp_1710, tramp_1711,
    tramp_1712, tramp_1713, tramp_1714, tramp_1715, tramp_1716, tramp_1717, tramp_1718, tramp_1719,
    tramp_1720, tramp_1721, tramp_1722, tramp_1723, tramp_1724, tramp_1725, tramp_1726, tramp_1727,
    tramp_1728, tramp_1729, tramp_1730, tramp_1731, tramp_1732, tramp_1733, tramp_1734, tramp_1735,
    tramp_1736, tramp_1737, tramp_1738, tramp_1739, tramp_1740, tramp_1741, tramp_1742, tramp_1743,
    tramp_1744, tramp_1745, tramp_1746, tramp_1747, tramp_1748, tramp_1749, tramp_1750, tramp_1751,
    tramp_1752, tramp_1753, tramp_1754, tramp_1755, tramp_1756, tramp_1757, tramp_1758, tramp_1759,
    tramp_1760, tramp_1761, tramp_1762, tramp_1763, tramp_1764, tramp_1765, tramp_1766, tramp_1767,
    tramp_1768, tramp_1769, tramp_1770, tramp_1771, tramp_1772, tramp_1773, tramp_1774, tramp_1775,
    tramp_1776, tramp_1777, tramp_1778, tramp_1779, tramp_1780, tramp_1781, tramp_1782, tramp_1783,
    tramp_1784, tramp_1785, tramp_1786, tramp_1787, tramp_1788, tramp_1789, tramp_1790, tramp_1791,
    tramp_1792, tramp_1793, tramp_1794, tramp_1795, tramp_1796, tramp_1797, tramp_1798, tramp_1799,
    tramp_1800, tramp_1801, tramp_1802, tramp_1803, tramp_1804, tramp_1805, tramp_1806, tramp_1807,
    tramp_1808, tramp_1809, tramp_1810, tramp_1811, tramp_1812, tramp_1813, tramp_1814, tramp_1815,
    tramp_1816, tramp_1817, tramp_1818, tramp_1819, tramp_1820, tramp_1821, tramp_1822, tramp_1823,
    tramp_1824, tramp_1825, tramp_1826, tramp_1827, tramp_1828, tramp_1829, tramp_1830, tramp_1831,
    tramp_1832, tramp_1833, tramp_1834, tramp_1835, tramp_1836, tramp_1837, tramp_1838, tramp_1839,
    tramp_1840, tramp_1841, tramp_1842, tramp_1843, tramp_1844, tramp_1845, tramp_1846, tramp_1847,
    tramp_1848, tramp_1849, tramp_1850, tramp_1851, tramp_1852, tramp_1853, tramp_1854, tramp_1855,
    tramp_1856, tramp_1857, tramp_1858, tramp_1859, tramp_1860, tramp_1861, tramp_1862, tramp_1863,
    tramp_1864, tramp_1865, tramp_1866, tramp_1867, tramp_1868, tramp_1869, tramp_1870, tramp_1871,
    tramp_1872, tramp_1873, tramp_1874, tramp_1875, tramp_1876, tramp_1877, tramp_1878, tramp_1879,
    tramp_1880, tramp_1881, tramp_1882, tramp_1883, tramp_1884, tramp_1885, tramp_1886, tramp_1887,
    tramp_1888, tramp_1889, tramp_1890, tramp_1891, tramp_1892, tramp_1893, tramp_1894, tramp_1895,
    tramp_1896, tramp_1897, tramp_1898, tramp_1899, tramp_1900, tramp_1901, tramp_1902, tramp_1903,
    tramp_1904, tramp_1905, tramp_1906, tramp_1907, tramp_1908, tramp_1909, tramp_1910, tramp_1911,
    tramp_1912, tramp_1913, tramp_1914, tramp_1915, tramp_1916, tramp_1917, tramp_1918, tramp_1919,
    tramp_1920, tramp_1921, tramp_1922, tramp_1923, tramp_1924, tramp_1925, tramp_1926, tramp_1927,
    tramp_1928, tramp_1929, tramp_1930, tramp_1931, tramp_1932, tramp_1933, tramp_1934, tramp_1935,
    tramp_1936, tramp_1937, tramp_1938, tramp_1939, tramp_1940, tramp_1941, tramp_1942, tramp_1943,
    tramp_1944, tramp_1945, tramp_1946, tramp_1947, tramp_1948, tramp_1949, tramp_1950, tramp_1951,
    tramp_1952, tramp_1953, tramp_1954, tramp_1955, tramp_1956, tramp_1957, tramp_1958, tramp_1959,
    tramp_1960, tramp_1961, tramp_1962, tramp_1963, tramp_1964, tramp_1965, tramp_1966, tramp_1967,
    tramp_1968, tramp_1969, tramp_1970, tramp_1971, tramp_1972, tramp_1973, tramp_1974, tramp_1975,
    tramp_1976, tramp_1977, tramp_1978, tramp_1979, tramp_1980, tramp_1981, tramp_1982, tramp_1983,
    tramp_1984, tramp_1985, tramp_1986, tramp_1987, tramp_1988, tramp_1989, tramp_1990, tramp_1991,
    tramp_1992, tramp_1993, tramp_1994, tramp_1995, tramp_1996, tramp_1997, tramp_1998, tramp_1999,
    tramp_2000, tramp_2001, tramp_2002, tramp_2003, tramp_2004, tramp_2005, tramp_2006, tramp_2007,
    tramp_2008, tramp_2009, tramp_2010, tramp_2011, tramp_2012, tramp_2013, tramp_2014, tramp_2015,
    tramp_2016, tramp_2017, tramp_2018, tramp_2019, tramp_2020, tramp_2021, tramp_2022, tramp_2023,
    tramp_2024, tramp_2025, tramp_2026, tramp_2027, tramp_2028, tramp_2029, tramp_2030, tramp_2031,
    tramp_2032, tramp_2033, tramp_2034, tramp_2035, tramp_2036, tramp_2037, tramp_2038, tramp_2039,
    tramp_2040, tramp_2041, tramp_2042, tramp_2043, tramp_2044, tramp_2045, tramp_2046, tramp_2047,
    tramp_2048, tramp_2049, tramp_2050, tramp_2051, tramp_2052, tramp_2053, tramp_2054, tramp_2055,
    tramp_2056, tramp_2057, tramp_2058, tramp_2059, tramp_2060, tramp_2061, tramp_2062, tramp_2063,
    tramp_2064, tramp_2065, tramp_2066, tramp_2067, tramp_2068, tramp_2069, tramp_2070, tramp_2071,
    tramp_2072, tramp_2073, tramp_2074, tramp_2075, tramp_2076, tramp_2077, tramp_2078, tramp_2079,
    tramp_2080, tramp_2081, tramp_2082, tramp_2083, tramp_2084, tramp_2085, tramp_2086, tramp_2087,
    tramp_2088, tramp_2089, tramp_2090, tramp_2091, tramp_2092, tramp_2093, tramp_2094, tramp_2095,
    tramp_2096, tramp_2097, tramp_2098, tramp_2099, tramp_2100, tramp_2101, tramp_2102, tramp_2103,
    tramp_2104, tramp_2105, tramp_2106, tramp_2107, tramp_2108, tramp_2109, tramp_2110, tramp_2111,
    tramp_2112, tramp_2113, tramp_2114, tramp_2115, tramp_2116, tramp_2117, tramp_2118, tramp_2119,
    tramp_2120, tramp_2121, tramp_2122, tramp_2123, tramp_2124, tramp_2125, tramp_2126, tramp_2127,
    tramp_2128, tramp_2129, tramp_2130, tramp_2131, tramp_2132, tramp_2133, tramp_2134, tramp_2135,
    tramp_2136, tramp_2137, tramp_2138, tramp_2139, tramp_2140, tramp_2141, tramp_2142, tramp_2143,
    tramp_2144, tramp_2145, tramp_2146, tramp_2147, tramp_2148, tramp_2149, tramp_2150, tramp_2151,
    tramp_2152, tramp_2153, tramp_2154, tramp_2155, tramp_2156, tramp_2157, tramp_2158, tramp_2159,
    tramp_2160, tramp_2161, tramp_2162, tramp_2163, tramp_2164, tramp_2165, tramp_2166, tramp_2167,
    tramp_2168, tramp_2169, tramp_2170, tramp_2171, tramp_2172, tramp_2173, tramp_2174, tramp_2175,
    tramp_2176, tramp_2177, tramp_2178, tramp_2179, tramp_2180, tramp_2181, tramp_2182, tramp_2183,
    tramp_2184, tramp_2185, tramp_2186, tramp_2187, tramp_2188, tramp_2189, tramp_2190, tramp_2191,
    tramp_2192, tramp_2193, tramp_2194, tramp_2195, tramp_2196, tramp_2197, tramp_2198, tramp_2199,
    tramp_2200, tramp_2201, tramp_2202, tramp_2203, tramp_2204, tramp_2205, tramp_2206, tramp_2207,
    tramp_2208, tramp_2209, tramp_2210, tramp_2211, tramp_2212, tramp_2213, tramp_2214, tramp_2215,
    tramp_2216, tramp_2217, tramp_2218, tramp_2219, tramp_2220, tramp_2221, tramp_2222, tramp_2223,
    tramp_2224, tramp_2225, tramp_2226, tramp_2227, tramp_2228, tramp_2229, tramp_2230, tramp_2231,
    tramp_2232, tramp_2233, tramp_2234, tramp_2235, tramp_2236, tramp_2237, tramp_2238, tramp_2239,
    tramp_2240, tramp_2241, tramp_2242, tramp_2243, tramp_2244, tramp_2245, tramp_2246, tramp_2247,
    tramp_2248, tramp_2249, tramp_2250, tramp_2251, tramp_2252, tramp_2253, tramp_2254, tramp_2255,
    tramp_2256, tramp_2257, tramp_2258, tramp_2259, tramp_2260, tramp_2261, tramp_2262, tramp_2263,
    tramp_2264, tramp_2265, tramp_2266, tramp_2267, tramp_2268, tramp_2269, tramp_2270, tramp_2271,
    tramp_2272, tramp_2273, tramp_2274, tramp_2275, tramp_2276, tramp_2277, tramp_2278, tramp_2279,
    tramp_2280, tramp_2281, tramp_2282, tramp_2283, tramp_2284, tramp_2285, tramp_2286, tramp_2287,
    tramp_2288, tramp_2289, tramp_2290, tramp_2291, tramp_2292, tramp_2293, tramp_2294, tramp_2295,
    tramp_2296, tramp_2297, tramp_2298, tramp_2299, tramp_2300, tramp_2301, tramp_2302, tramp_2303,
    tramp_2304, tramp_2305, tramp_2306, tramp_2307, tramp_2308, tramp_2309, tramp_2310, tramp_2311,
    tramp_2312, tramp_2313, tramp_2314, tramp_2315, tramp_2316, tramp_2317, tramp_2318, tramp_2319,
    tramp_2320, tramp_2321, tramp_2322, tramp_2323, tramp_2324, tramp_2325, tramp_2326, tramp_2327,
    tramp_2328, tramp_2329, tramp_2330, tramp_2331, tramp_2332, tramp_2333, tramp_2334, tramp_2335,
    tramp_2336, tramp_2337, tramp_2338, tramp_2339, tramp_2340, tramp_2341, tramp_2342, tramp_2343,
    tramp_2344, tramp_2345, tramp_2346, tramp_2347, tramp_2348, tramp_2349, tramp_2350, tramp_2351,
    tramp_2352, tramp_2353, tramp_2354, tramp_2355, tramp_2356, tramp_2357, tramp_2358, tramp_2359,
    tramp_2360, tramp_2361, tramp_2362, tramp_2363, tramp_2364, tramp_2365, tramp_2366, tramp_2367,
    tramp_2368, tramp_2369, tramp_2370, tramp_2371, tramp_2372, tramp_2373, tramp_2374, tramp_2375,
    tramp_2376, tramp_2377, tramp_2378, tramp_2379, tramp_2380, tramp_2381, tramp_2382, tramp_2383,
    tramp_2384, tramp_2385, tramp_2386, tramp_2387, tramp_2388, tramp_2389, tramp_2390, tramp_2391,
    tramp_2392, tramp_2393, tramp_2394, tramp_2395, tramp_2396, tramp_2397, tramp_2398, tramp_2399,
    tramp_2400, tramp_2401, tramp_2402, tramp_2403, tramp_2404, tramp_2405, tramp_2406, tramp_2407,
    tramp_2408, tramp_2409, tramp_2410, tramp_2411, tramp_2412, tramp_2413, tramp_2414, tramp_2415,
    tramp_2416, tramp_2417, tramp_2418, tramp_2419, tramp_2420, tramp_2421, tramp_2422, tramp_2423,
    tramp_2424, tramp_2425, tramp_2426, tramp_2427, tramp_2428, tramp_2429, tramp_2430, tramp_2431,
    tramp_2432, tramp_2433, tramp_2434, tramp_2435, tramp_2436, tramp_2437, tramp_2438, tramp_2439,
    tramp_2440, tramp_2441, tramp_2442, tramp_2443, tramp_2444, tramp_2445, tramp_2446, tramp_2447,
    tramp_2448, tramp_2449, tramp_2450, tramp_2451, tramp_2452, tramp_2453, tramp_2454, tramp_2455,
    tramp_2456, tramp_2457, tramp_2458, tramp_2459, tramp_2460, tramp_2461, tramp_2462, tramp_2463,
    tramp_2464, tramp_2465, tramp_2466, tramp_2467, tramp_2468, tramp_2469, tramp_2470, tramp_2471,
    tramp_2472, tramp_2473, tramp_2474, tramp_2475, tramp_2476, tramp_2477, tramp_2478, tramp_2479,
    tramp_2480, tramp_2481, tramp_2482, tramp_2483, tramp_2484, tramp_2485, tramp_2486, tramp_2487,
    tramp_2488, tramp_2489, tramp_2490, tramp_2491, tramp_2492, tramp_2493, tramp_2494, tramp_2495,
    tramp_2496, tramp_2497, tramp_2498, tramp_2499, tramp_2500, tramp_2501, tramp_2502, tramp_2503,
    tramp_2504, tramp_2505, tramp_2506, tramp_2507, tramp_2508, tramp_2509, tramp_2510, tramp_2511,
    tramp_2512, tramp_2513, tramp_2514, tramp_2515, tramp_2516, tramp_2517, tramp_2518, tramp_2519,
    tramp_2520, tramp_2521, tramp_2522, tramp_2523, tramp_2524, tramp_2525, tramp_2526, tramp_2527,
    tramp_2528, tramp_2529, tramp_2530, tramp_2531, tramp_2532, tramp_2533, tramp_2534, tramp_2535,
    tramp_2536, tramp_2537, tramp_2538, tramp_2539, tramp_2540, tramp_2541, tramp_2542, tramp_2543,
    tramp_2544, tramp_2545, tramp_2546, tramp_2547, tramp_2548, tramp_2549, tramp_2550, tramp_2551,
    tramp_2552, tramp_2553, tramp_2554, tramp_2555, tramp_2556, tramp_2557, tramp_2558, tramp_2559,
    tramp_2560, tramp_2561, tramp_2562, tramp_2563, tramp_2564, tramp_2565, tramp_2566, tramp_2567,
    tramp_2568, tramp_2569, tramp_2570, tramp_2571, tramp_2572, tramp_2573, tramp_2574, tramp_2575,
    tramp_2576, tramp_2577, tramp_2578, tramp_2579, tramp_2580, tramp_2581, tramp_2582, tramp_2583,
    tramp_2584, tramp_2585, tramp_2586, tramp_2587, tramp_2588, tramp_2589, tramp_2590, tramp_2591,
    tramp_2592, tramp_2593, tramp_2594, tramp_2595, tramp_2596, tramp_2597, tramp_2598, tramp_2599,
    tramp_2600, tramp_2601, tramp_2602, tramp_2603, tramp_2604, tramp_2605, tramp_2606, tramp_2607,
    tramp_2608, tramp_2609, tramp_2610, tramp_2611, tramp_2612, tramp_2613, tramp_2614, tramp_2615,
    tramp_2616, tramp_2617, tramp_2618, tramp_2619, tramp_2620, tramp_2621, tramp_2622, tramp_2623,
    tramp_2624, tramp_2625, tramp_2626, tramp_2627, tramp_2628, tramp_2629, tramp_2630, tramp_2631,
    tramp_2632, tramp_2633, tramp_2634, tramp_2635, tramp_2636, tramp_2637, tramp_2638, tramp_2639,
    tramp_2640, tramp_2641, tramp_2642, tramp_2643, tramp_2644, tramp_2645, tramp_2646, tramp_2647,
    tramp_2648, tramp_2649, tramp_2650, tramp_2651, tramp_2652, tramp_2653, tramp_2654, tramp_2655,
    tramp_2656, tramp_2657, tramp_2658, tramp_2659, tramp_2660, tramp_2661, tramp_2662, tramp_2663,
    tramp_2664, tramp_2665, tramp_2666, tramp_2667, tramp_2668, tramp_2669, tramp_2670, tramp_2671,
    tramp_2672, tramp_2673, tramp_2674, tramp_2675, tramp_2676, tramp_2677, tramp_2678, tramp_2679,
    tramp_2680, tramp_2681, tramp_2682, tramp_2683, tramp_2684, tramp_2685, tramp_2686, tramp_2687,
    tramp_2688, tramp_2689, tramp_2690, tramp_2691, tramp_2692, tramp_2693, tramp_2694, tramp_2695,
    tramp_2696, tramp_2697, tramp_2698, tramp_2699, tramp_2700, tramp_2701, tramp_2702, tramp_2703,
    tramp_2704, tramp_2705, tramp_2706, tramp_2707, tramp_2708, tramp_2709, tramp_2710, tramp_2711,
    tramp_2712, tramp_2713, tramp_2714, tramp_2715, tramp_2716, tramp_2717, tramp_2718, tramp_2719,
    tramp_2720, tramp_2721, tramp_2722, tramp_2723, tramp_2724, tramp_2725, tramp_2726, tramp_2727,
    tramp_2728, tramp_2729, tramp_2730, tramp_2731, tramp_2732, tramp_2733, tramp_2734, tramp_2735,
    tramp_2736, tramp_2737, tramp_2738, tramp_2739, tramp_2740, tramp_2741, tramp_2742, tramp_2743,
    tramp_2744, tramp_2745, tramp_2746, tramp_2747, tramp_2748, tramp_2749, tramp_2750, tramp_2751,
    tramp_2752, tramp_2753, tramp_2754, tramp_2755, tramp_2756, tramp_2757, tramp_2758, tramp_2759,
    tramp_2760, tramp_2761, tramp_2762, tramp_2763, tramp_2764, tramp_2765, tramp_2766, tramp_2767,
    tramp_2768, tramp_2769, tramp_2770, tramp_2771, tramp_2772, tramp_2773, tramp_2774, tramp_2775,
    tramp_2776, tramp_2777, tramp_2778, tramp_2779, tramp_2780, tramp_2781, tramp_2782, tramp_2783,
    tramp_2784, tramp_2785, tramp_2786, tramp_2787, tramp_2788, tramp_2789, tramp_2790, tramp_2791,
    tramp_2792, tramp_2793, tramp_2794, tramp_2795, tramp_2796, tramp_2797, tramp_2798, tramp_2799,
    tramp_2800, tramp_2801, tramp_2802, tramp_2803, tramp_2804, tramp_2805, tramp_2806, tramp_2807,
    tramp_2808, tramp_2809, tramp_2810, tramp_2811, tramp_2812, tramp_2813, tramp_2814, tramp_2815,
    tramp_2816, tramp_2817, tramp_2818, tramp_2819, tramp_2820, tramp_2821, tramp_2822, tramp_2823,
    tramp_2824, tramp_2825, tramp_2826, tramp_2827, tramp_2828, tramp_2829, tramp_2830, tramp_2831,
    tramp_2832, tramp_2833, tramp_2834, tramp_2835, tramp_2836, tramp_2837, tramp_2838, tramp_2839,
    tramp_2840, tramp_2841, tramp_2842, tramp_2843, tramp_2844, tramp_2845, tramp_2846, tramp_2847,
    tramp_2848, tramp_2849, tramp_2850, tramp_2851, tramp_2852, tramp_2853, tramp_2854, tramp_2855,
    tramp_2856, tramp_2857, tramp_2858, tramp_2859, tramp_2860, tramp_2861, tramp_2862, tramp_2863,
    tramp_2864, tramp_2865, tramp_2866, tramp_2867, tramp_2868, tramp_2869, tramp_2870, tramp_2871,
    tramp_2872, tramp_2873, tramp_2874, tramp_2875, tramp_2876, tramp_2877, tramp_2878, tramp_2879,
    tramp_2880, tramp_2881, tramp_2882, tramp_2883, tramp_2884, tramp_2885, tramp_2886, tramp_2887,
    tramp_2888, tramp_2889, tramp_2890, tramp_2891, tramp_2892, tramp_2893, tramp_2894, tramp_2895,
    tramp_2896, tramp_2897, tramp_2898, tramp_2899, tramp_2900, tramp_2901, tramp_2902, tramp_2903,
    tramp_2904, tramp_2905, tramp_2906, tramp_2907, tramp_2908, tramp_2909, tramp_2910, tramp_2911,
    tramp_2912, tramp_2913, tramp_2914, tramp_2915, tramp_2916, tramp_2917, tramp_2918, tramp_2919,
    tramp_2920, tramp_2921, tramp_2922, tramp_2923, tramp_2924, tramp_2925, tramp_2926, tramp_2927,
    tramp_2928, tramp_2929, tramp_2930, tramp_2931, tramp_2932, tramp_2933, tramp_2934, tramp_2935,
    tramp_2936, tramp_2937, tramp_2938, tramp_2939, tramp_2940, tramp_2941, tramp_2942, tramp_2943,
    tramp_2944, tramp_2945, tramp_2946, tramp_2947, tramp_2948, tramp_2949, tramp_2950, tramp_2951,
    tramp_2952, tramp_2953, tramp_2954, tramp_2955, tramp_2956, tramp_2957, tramp_2958, tramp_2959,
    tramp_2960, tramp_2961, tramp_2962, tramp_2963, tramp_2964, tramp_2965, tramp_2966, tramp_2967,
    tramp_2968, tramp_2969, tramp_2970, tramp_2971, tramp_2972, tramp_2973, tramp_2974, tramp_2975,
    tramp_2976, tramp_2977, tramp_2978, tramp_2979, tramp_2980, tramp_2981, tramp_2982, tramp_2983,
    tramp_2984, tramp_2985, tramp_2986, tramp_2987, tramp_2988, tramp_2989, tramp_2990, tramp_2991,
    tramp_2992, tramp_2993, tramp_2994, tramp_2995, tramp_2996, tramp_2997, tramp_2998, tramp_2999,
    tramp_3000, tramp_3001, tramp_3002, tramp_3003, tramp_3004, tramp_3005, tramp_3006, tramp_3007,
    tramp_3008, tramp_3009, tramp_3010, tramp_3011, tramp_3012, tramp_3013, tramp_3014, tramp_3015,
    tramp_3016, tramp_3017, tramp_3018, tramp_3019, tramp_3020, tramp_3021, tramp_3022, tramp_3023,
    tramp_3024, tramp_3025, tramp_3026, tramp_3027, tramp_3028, tramp_3029, tramp_3030, tramp_3031,
    tramp_3032, tramp_3033, tramp_3034, tramp_3035, tramp_3036, tramp_3037, tramp_3038, tramp_3039,
    tramp_3040, tramp_3041, tramp_3042, tramp_3043, tramp_3044, tramp_3045, tramp_3046, tramp_3047,
    tramp_3048, tramp_3049, tramp_3050, tramp_3051, tramp_3052, tramp_3053, tramp_3054, tramp_3055,
    tramp_3056, tramp_3057, tramp_3058, tramp_3059, tramp_3060, tramp_3061, tramp_3062, tramp_3063,
    tramp_3064, tramp_3065, tramp_3066, tramp_3067, tramp_3068, tramp_3069, tramp_3070, tramp_3071,
    tramp_3072, tramp_3073, tramp_3074, tramp_3075, tramp_3076, tramp_3077, tramp_3078, tramp_3079,
    tramp_3080, tramp_3081, tramp_3082, tramp_3083, tramp_3084, tramp_3085, tramp_3086, tramp_3087,
    tramp_3088, tramp_3089, tramp_3090, tramp_3091, tramp_3092, tramp_3093, tramp_3094, tramp_3095,
    tramp_3096, tramp_3097, tramp_3098, tramp_3099, tramp_3100, tramp_3101, tramp_3102, tramp_3103,
    tramp_3104, tramp_3105, tramp_3106, tramp_3107, tramp_3108, tramp_3109, tramp_3110, tramp_3111,
    tramp_3112, tramp_3113, tramp_3114, tramp_3115, tramp_3116, tramp_3117, tramp_3118, tramp_3119,
    tramp_3120, tramp_3121, tramp_3122, tramp_3123, tramp_3124, tramp_3125, tramp_3126, tramp_3127,
    tramp_3128, tramp_3129, tramp_3130, tramp_3131, tramp_3132, tramp_3133, tramp_3134, tramp_3135,
    tramp_3136, tramp_3137, tramp_3138, tramp_3139, tramp_3140, tramp_3141, tramp_3142, tramp_3143,
    tramp_3144, tramp_3145, tramp_3146, tramp_3147, tramp_3148, tramp_3149, tramp_3150, tramp_3151,
    tramp_3152, tramp_3153, tramp_3154, tramp_3155, tramp_3156, tramp_3157, tramp_3158, tramp_3159,
    tramp_3160, tramp_3161, tramp_3162, tramp_3163, tramp_3164, tramp_3165, tramp_3166, tramp_3167,
    tramp_3168, tramp_3169, tramp_3170, tramp_3171, tramp_3172, tramp_3173, tramp_3174, tramp_3175,
    tramp_3176, tramp_3177, tramp_3178, tramp_3179, tramp_3180, tramp_3181, tramp_3182, tramp_3183,
    tramp_3184, tramp_3185, tramp_3186, tramp_3187, tramp_3188, tramp_3189, tramp_3190, tramp_3191,
    tramp_3192, tramp_3193, tramp_3194, tramp_3195, tramp_3196, tramp_3197, tramp_3198, tramp_3199,
    tramp_3200, tramp_3201, tramp_3202, tramp_3203, tramp_3204, tramp_3205, tramp_3206, tramp_3207,
    tramp_3208, tramp_3209, tramp_3210, tramp_3211, tramp_3212, tramp_3213, tramp_3214, tramp_3215,
    tramp_3216, tramp_3217, tramp_3218, tramp_3219, tramp_3220, tramp_3221, tramp_3222, tramp_3223,
    tramp_3224, tramp_3225, tramp_3226, tramp_3227, tramp_3228, tramp_3229, tramp_3230, tramp_3231,
    tramp_3232, tramp_3233, tramp_3234, tramp_3235, tramp_3236, tramp_3237, tramp_3238, tramp_3239,
    tramp_3240, tramp_3241, tramp_3242, tramp_3243, tramp_3244, tramp_3245, tramp_3246, tramp_3247,
    tramp_3248, tramp_3249, tramp_3250, tramp_3251, tramp_3252, tramp_3253, tramp_3254, tramp_3255,
    tramp_3256, tramp_3257, tramp_3258, tramp_3259, tramp_3260, tramp_3261, tramp_3262, tramp_3263,
    tramp_3264, tramp_3265, tramp_3266, tramp_3267, tramp_3268, tramp_3269, tramp_3270, tramp_3271,
    tramp_3272, tramp_3273, tramp_3274, tramp_3275, tramp_3276, tramp_3277, tramp_3278, tramp_3279,
    tramp_3280, tramp_3281, tramp_3282, tramp_3283, tramp_3284, tramp_3285, tramp_3286, tramp_3287,
    tramp_3288, tramp_3289, tramp_3290, tramp_3291, tramp_3292, tramp_3293, tramp_3294, tramp_3295,
    tramp_3296, tramp_3297, tramp_3298, tramp_3299, tramp_3300, tramp_3301, tramp_3302, tramp_3303,
    tramp_3304, tramp_3305, tramp_3306, tramp_3307, tramp_3308, tramp_3309, tramp_3310, tramp_3311,
    tramp_3312, tramp_3313, tramp_3314, tramp_3315, tramp_3316, tramp_3317, tramp_3318, tramp_3319,
    tramp_3320, tramp_3321, tramp_3322, tramp_3323, tramp_3324, tramp_3325, tramp_3326, tramp_3327,
    tramp_3328, tramp_3329, tramp_3330, tramp_3331, tramp_3332, tramp_3333, tramp_3334, tramp_3335,
    tramp_3336, tramp_3337, tramp_3338, tramp_3339, tramp_3340, tramp_3341, tramp_3342, tramp_3343,
    tramp_3344, tramp_3345, tramp_3346, tramp_3347, tramp_3348, tramp_3349, tramp_3350, tramp_3351,
    tramp_3352, tramp_3353, tramp_3354, tramp_3355, tramp_3356, tramp_3357, tramp_3358, tramp_3359,
    tramp_3360, tramp_3361, tramp_3362, tramp_3363, tramp_3364, tramp_3365, tramp_3366, tramp_3367,
    tramp_3368, tramp_3369, tramp_3370, tramp_3371, tramp_3372, tramp_3373, tramp_3374, tramp_3375,
    tramp_3376, tramp_3377, tramp_3378, tramp_3379, tramp_3380, tramp_3381, tramp_3382, tramp_3383,
    tramp_3384, tramp_3385, tramp_3386, tramp_3387, tramp_3388, tramp_3389, tramp_3390, tramp_3391,
    tramp_3392, tramp_3393, tramp_3394, tramp_3395, tramp_3396, tramp_3397, tramp_3398, tramp_3399,
    tramp_3400, tramp_3401, tramp_3402, tramp_3403, tramp_3404, tramp_3405, tramp_3406, tramp_3407,
    tramp_3408, tramp_3409, tramp_3410, tramp_3411, tramp_3412, tramp_3413, tramp_3414, tramp_3415,
    tramp_3416, tramp_3417, tramp_3418, tramp_3419, tramp_3420, tramp_3421, tramp_3422, tramp_3423,
    tramp_3424, tramp_3425, tramp_3426, tramp_3427, tramp_3428, tramp_3429, tramp_3430, tramp_3431,
    tramp_3432, tramp_3433, tramp_3434, tramp_3435, tramp_3436, tramp_3437, tramp_3438, tramp_3439,
    tramp_3440, tramp_3441, tramp_3442, tramp_3443, tramp_3444, tramp_3445, tramp_3446, tramp_3447,
    tramp_3448, tramp_3449, tramp_3450, tramp_3451, tramp_3452, tramp_3453, tramp_3454, tramp_3455,
    tramp_3456, tramp_3457, tramp_3458, tramp_3459, tramp_3460, tramp_3461, tramp_3462, tramp_3463,
    tramp_3464, tramp_3465, tramp_3466, tramp_3467, tramp_3468, tramp_3469, tramp_3470, tramp_3471,
    tramp_3472, tramp_3473, tramp_3474, tramp_3475, tramp_3476, tramp_3477, tramp_3478, tramp_3479,
    tramp_3480, tramp_3481, tramp_3482, tramp_3483, tramp_3484, tramp_3485, tramp_3486, tramp_3487,
    tramp_3488, tramp_3489, tramp_3490, tramp_3491, tramp_3492, tramp_3493, tramp_3494, tramp_3495,
    tramp_3496, tramp_3497, tramp_3498, tramp_3499, tramp_3500, tramp_3501, tramp_3502, tramp_3503,
    tramp_3504, tramp_3505, tramp_3506, tramp_3507, tramp_3508, tramp_3509, tramp_3510, tramp_3511,
    tramp_3512, tramp_3513, tramp_3514, tramp_3515, tramp_3516, tramp_3517, tramp_3518, tramp_3519,
    tramp_3520, tramp_3521, tramp_3522, tramp_3523, tramp_3524, tramp_3525, tramp_3526, tramp_3527,
    tramp_3528, tramp_3529, tramp_3530, tramp_3531, tramp_3532, tramp_3533, tramp_3534, tramp_3535,
    tramp_3536, tramp_3537, tramp_3538, tramp_3539, tramp_3540, tramp_3541, tramp_3542, tramp_3543,
    tramp_3544, tramp_3545, tramp_3546, tramp_3547, tramp_3548, tramp_3549, tramp_3550, tramp_3551,
    tramp_3552, tramp_3553, tramp_3554, tramp_3555, tramp_3556, tramp_3557, tramp_3558, tramp_3559,
    tramp_3560, tramp_3561, tramp_3562, tramp_3563, tramp_3564, tramp_3565, tramp_3566, tramp_3567,
    tramp_3568, tramp_3569, tramp_3570, tramp_3571, tramp_3572, tramp_3573, tramp_3574, tramp_3575,
    tramp_3576, tramp_3577, tramp_3578, tramp_3579, tramp_3580, tramp_3581, tramp_3582, tramp_3583,
    tramp_3584, tramp_3585, tramp_3586, tramp_3587, tramp_3588, tramp_3589, tramp_3590, tramp_3591,
    tramp_3592, tramp_3593, tramp_3594, tramp_3595, tramp_3596, tramp_3597, tramp_3598, tramp_3599,
    tramp_3600, tramp_3601, tramp_3602, tramp_3603, tramp_3604, tramp_3605, tramp_3606, tramp_3607,
    tramp_3608, tramp_3609, tramp_3610, tramp_3611, tramp_3612, tramp_3613, tramp_3614, tramp_3615,
    tramp_3616, tramp_3617, tramp_3618, tramp_3619, tramp_3620, tramp_3621, tramp_3622, tramp_3623,
    tramp_3624, tramp_3625, tramp_3626, tramp_3627, tramp_3628, tramp_3629, tramp_3630, tramp_3631,
    tramp_3632, tramp_3633, tramp_3634, tramp_3635, tramp_3636, tramp_3637, tramp_3638, tramp_3639,
    tramp_3640, tramp_3641, tramp_3642, tramp_3643, tramp_3644, tramp_3645, tramp_3646, tramp_3647,
    tramp_3648, tramp_3649, tramp_3650, tramp_3651, tramp_3652, tramp_3653, tramp_3654, tramp_3655,
    tramp_3656, tramp_3657, tramp_3658, tramp_3659, tramp_3660, tramp_3661, tramp_3662, tramp_3663,
    tramp_3664, tramp_3665, tramp_3666, tramp_3667, tramp_3668, tramp_3669, tramp_3670, tramp_3671,
    tramp_3672, tramp_3673, tramp_3674, tramp_3675, tramp_3676, tramp_3677, tramp_3678, tramp_3679,
    tramp_3680, tramp_3681, tramp_3682, tramp_3683, tramp_3684, tramp_3685, tramp_3686, tramp_3687,
    tramp_3688, tramp_3689, tramp_3690, tramp_3691, tramp_3692, tramp_3693, tramp_3694, tramp_3695,
    tramp_3696, tramp_3697, tramp_3698, tramp_3699, tramp_3700, tramp_3701, tramp_3702, tramp_3703,
    tramp_3704, tramp_3705, tramp_3706, tramp_3707, tramp_3708, tramp_3709, tramp_3710, tramp_3711,
    tramp_3712, tramp_3713, tramp_3714, tramp_3715, tramp_3716, tramp_3717, tramp_3718, tramp_3719,
    tramp_3720, tramp_3721, tramp_3722, tramp_3723, tramp_3724, tramp_3725, tramp_3726, tramp_3727,
    tramp_3728, tramp_3729, tramp_3730, tramp_3731, tramp_3732, tramp_3733, tramp_3734, tramp_3735,
    tramp_3736, tramp_3737, tramp_3738, tramp_3739, tramp_3740, tramp_3741, tramp_3742, tramp_3743,
    tramp_3744, tramp_3745, tramp_3746, tramp_3747, tramp_3748, tramp_3749, tramp_3750, tramp_3751,
    tramp_3752, tramp_3753, tramp_3754, tramp_3755, tramp_3756, tramp_3757, tramp_3758, tramp_3759,
    tramp_3760, tramp_3761, tramp_3762, tramp_3763, tramp_3764, tramp_3765, tramp_3766, tramp_3767,
    tramp_3768, tramp_3769, tramp_3770, tramp_3771, tramp_3772, tramp_3773, tramp_3774, tramp_3775,
    tramp_3776, tramp_3777, tramp_3778, tramp_3779, tramp_3780, tramp_3781, tramp_3782, tramp_3783,
    tramp_3784, tramp_3785, tramp_3786, tramp_3787, tramp_3788, tramp_3789, tramp_3790, tramp_3791,
    tramp_3792, tramp_3793, tramp_3794, tramp_3795, tramp_3796, tramp_3797, tramp_3798, tramp_3799,
    tramp_3800, tramp_3801, tramp_3802, tramp_3803, tramp_3804, tramp_3805, tramp_3806, tramp_3807,
    tramp_3808, tramp_3809, tramp_3810, tramp_3811, tramp_3812, tramp_3813, tramp_3814, tramp_3815,
    tramp_3816, tramp_3817, tramp_3818, tramp_3819, tramp_3820, tramp_3821, tramp_3822, tramp_3823,
    tramp_3824, tramp_3825, tramp_3826, tramp_3827, tramp_3828, tramp_3829, tramp_3830, tramp_3831,
    tramp_3832, tramp_3833, tramp_3834, tramp_3835, tramp_3836, tramp_3837, tramp_3838, tramp_3839,
    tramp_3840, tramp_3841, tramp_3842, tramp_3843, tramp_3844, tramp_3845, tramp_3846, tramp_3847,
    tramp_3848, tramp_3849, tramp_3850, tramp_3851, tramp_3852, tramp_3853, tramp_3854, tramp_3855,
    tramp_3856, tramp_3857, tramp_3858, tramp_3859, tramp_3860, tramp_3861, tramp_3862, tramp_3863,
    tramp_3864, tramp_3865, tramp_3866, tramp_3867, tramp_3868, tramp_3869, tramp_3870, tramp_3871,
    tramp_3872, tramp_3873, tramp_3874, tramp_3875, tramp_3876, tramp_3877, tramp_3878, tramp_3879,
    tramp_3880, tramp_3881, tramp_3882, tramp_3883, tramp_3884, tramp_3885, tramp_3886, tramp_3887,
    tramp_3888, tramp_3889, tramp_3890, tramp_3891, tramp_3892, tramp_3893, tramp_3894, tramp_3895,
    tramp_3896, tramp_3897, tramp_3898, tramp_3899, tramp_3900, tramp_3901, tramp_3902, tramp_3903,
    tramp_3904, tramp_3905, tramp_3906, tramp_3907, tramp_3908, tramp_3909, tramp_3910, tramp_3911,
    tramp_3912, tramp_3913, tramp_3914, tramp_3915, tramp_3916, tramp_3917, tramp_3918, tramp_3919,
    tramp_3920, tramp_3921, tramp_3922, tramp_3923, tramp_3924, tramp_3925, tramp_3926, tramp_3927,
    tramp_3928, tramp_3929, tramp_3930, tramp_3931, tramp_3932, tramp_3933, tramp_3934, tramp_3935,
    tramp_3936, tramp_3937, tramp_3938, tramp_3939, tramp_3940, tramp_3941, tramp_3942, tramp_3943,
    tramp_3944, tramp_3945, tramp_3946, tramp_3947, tramp_3948, tramp_3949, tramp_3950, tramp_3951,
    tramp_3952, tramp_3953, tramp_3954, tramp_3955, tramp_3956, tramp_3957, tramp_3958, tramp_3959,
    tramp_3960, tramp_3961, tramp_3962, tramp_3963, tramp_3964, tramp_3965, tramp_3966, tramp_3967,
    tramp_3968, tramp_3969, tramp_3970, tramp_3971, tramp_3972, tramp_3973, tramp_3974, tramp_3975,
    tramp_3976, tramp_3977, tramp_3978, tramp_3979, tramp_3980, tramp_3981, tramp_3982, tramp_3983,
    tramp_3984, tramp_3985, tramp_3986, tramp_3987, tramp_3988, tramp_3989, tramp_3990, tramp_3991,
    tramp_3992, tramp_3993, tramp_3994, tramp_3995, tramp_3996, tramp_3997, tramp_3998, tramp_3999,
    tramp_4000, tramp_4001, tramp_4002, tramp_4003, tramp_4004, tramp_4005, tramp_4006, tramp_4007,
    tramp_4008, tramp_4009, tramp_4010, tramp_4011, tramp_4012, tramp_4013, tramp_4014, tramp_4015,
    tramp_4016, tramp_4017, tramp_4018, tramp_4019, tramp_4020, tramp_4021, tramp_4022, tramp_4023,
    tramp_4024, tramp_4025, tramp_4026, tramp_4027, tramp_4028, tramp_4029, tramp_4030, tramp_4031,
    tramp_4032, tramp_4033, tramp_4034, tramp_4035, tramp_4036, tramp_4037, tramp_4038, tramp_4039,
    tramp_4040, tramp_4041, tramp_4042, tramp_4043, tramp_4044, tramp_4045, tramp_4046, tramp_4047,
    tramp_4048, tramp_4049, tramp_4050, tramp_4051, tramp_4052, tramp_4053, tramp_4054, tramp_4055,
    tramp_4056, tramp_4057, tramp_4058, tramp_4059, tramp_4060, tramp_4061, tramp_4062, tramp_4063,
    tramp_4064, tramp_4065, tramp_4066, tramp_4067, tramp_4068, tramp_4069, tramp_4070, tramp_4071,
    tramp_4072, tramp_4073, tramp_4074, tramp_4075, tramp_4076, tramp_4077, tramp_4078, tramp_4079,
    tramp_4080, tramp_4081, tramp_4082, tramp_4083, tramp_4084, tramp_4085, tramp_4086, tramp_4087,
    tramp_4088, tramp_4089, tramp_4090, tramp_4091, tramp_4092, tramp_4093, tramp_4094, tramp_4095,
};
_Static_assert(N_ROUTINES <= TRAMP_POOL, "raise TRAMP_POOL");
_Static_assert(sizeof s_break >= TRAMP_POOL, "s_break holds one byte per trampoline");

static void init_mode(void)
{
    const char *m = getenv("DAH_READABLE"), *only = getenv("DAH_READABLE_ONLY");
    int i;

    index_fill();
    s_mode = !m ? MODE_OFF : !strcmp(m, "shadow") ? MODE_SHADOW
           : !strcmp(m, "shadow-all") ? MODE_SHADOW_ALL
           : !strcmp(m, "trace") ? MODE_TRACE
           : !strcmp(m, "on") ? MODE_ON
           : !strcmp(m, "capture") ? MODE_CAPTURE
           : !strcmp(m, "replay") ? MODE_REPLAY : MODE_OFF;
    for (i = 0; i < N_ROUTINES; i++)
        s_enabled[i] = s_mode != MODE_OFF;
    if (only && s_mode != MODE_OFF) {
        static char buf[16384];
        char *tok, *save = NULL;
        memset(s_enabled, 0, sizeof s_enabled);
        if (snprintf(buf, sizeof buf, "%s", only) >= (int)sizeof buf)
            fprintf(stderr, "Warning: DAH_READABLE_ONLY is longer than %d characters; "
                    "the routines past the cut are not enabled\n", (int)sizeof buf - 1);
        for (tok = strtok_r(buf, ", ", &save); tok; tok = strtok_r(NULL, ", ", &save)) {
            int k = routine_index((uint32_t)strtoul(tok, NULL, 16));
            if (k >= 0) s_enabled[k] = 1;
        }
    }
    if (getenv("DAH_READABLE_BREAK"))
    {
        const char *bk = getenv("DAH_READABLE_BREAK");
        char buf[2048], *tok, *save = NULL;
        snprintf(buf, sizeof buf, "%s", bk);
        for (tok = strtok_r(buf, ", ", &save); tok; tok = strtok_r(NULL, ", ", &save)) {
            if (!strcmp(tok, "all")) {
                memset(s_break, 1, sizeof s_break);
                continue;
            }
            int k = routine_index((uint32_t)strtoul(tok, NULL, 16));
            if (k >= 0) s_break[k] = 1;
        }
    }
    {
        /* DAH_LOD_BIAS: the detail-level routines run readable, biased
         * (small.c). Not in shadow mode: a biased result is a deliberate
         * mismatch, and the shadow run is the proof that nothing else is.
         * Set at all (1 included), the two routines run readable, so the F1
         * menu (src/dah_settings.c) can change dah_lod_bias while playing. */
        extern float dah_lod_bias;
        const char *lb = getenv("DAH_LOD_BIAS");
        float b = lb && lb[0] ? (float)atof(lb) : 1.0f;
        if (lb && lb[0] && b > 0.0f) {
            if (s_mode == MODE_SHADOW) {
                fprintf(stderr, "[READABLE] DAH_LOD_BIAS ignored in shadow mode\n");
            } else {
                int a = routine_index(0x000F34D0u), c = routine_index(0x000F6ED0u);
                if (s_mode == MODE_OFF) {
                    s_mode = MODE_ON;
                    memset(s_enabled, 0, sizeof s_enabled);
                }
                if (a >= 0) s_enabled[a] = 1;
                if (c >= 0) s_enabled[c] = 1;
                dah_lod_bias = b;
                fprintf(stderr, "[READABLE] detail levels biased x%.2f (DAH_LOD_BIAS)\n", b);
            }
        }
    }
    if (s_mode == MODE_TRACE && getenv("DAH_READABLE_TRACE_SPAN")) {
        if (snprintf(s_tr_paths, sizeof s_tr_paths, "%s", getenv("DAH_READABLE_TRACE_SPAN")) >= (int)sizeof s_tr_paths)
            fprintf(stderr, "Warning: DAH_READABLE_TRACE_SPAN is longer than %d characters and was cut\n",
                    TRACE_PATHS_MAX - 1);
    }
    if (s_mode == MODE_ON)
        leaflog_init();
    if (s_mode == MODE_TRACE && getenv("DAH_READABLE_TRACE_FRAME"))
        s_tr_frame = (uint32_t)strtoul(getenv("DAH_READABLE_TRACE_FRAME"), NULL, 0) & ~3u;
    if (s_mode != MODE_OFF) {
        fprintf(stderr, "[READABLE] mode %s, %d routines\n",
                s_mode == MODE_SHADOW ? "shadow" : s_mode == MODE_SHADOW_ALL ? "shadow-all"
                : s_mode == MODE_TRACE ? "trace" : s_mode == MODE_CAPTURE ? "capture"
                : s_mode == MODE_REPLAY ? "replay" : "on", N_ROUTINES);
        if (s_mode != MODE_REPLAY && s_mode != MODE_CAPTURE)
            atexit(at_exit_summary);
    }
}

/* ---- DAH_READABLE_LEAFLOG: a cluster of readable routines, recorded at its edges ----
 *
 * DAH_READABLE=on with
 *   DAH_READABLE_LEAFLOG=<file>
 *   DAH_READABLE_LEAFLOG_ENTRY=0xVA,...   where the game calls into the cluster
 *   DAH_READABLE_LEAFLOG_INNER=0xVA,...   the cluster's other routines (its own
 *                                         calls to these are not recorded)
 *   DAH_READABLE_LEAFLOG_SPAN=...         ranges, TRACE_SPAN syntax, from the subject
 *   DAH_READABLE_LEAFLOG_SUBJECT=0xVA:off,...  an entry whose subject is [ecx+off]
 *                                         (default: the subject is ecx)
 *   DAH_READABLE_LEAFLOG_ECX_SPAN=...     extra ranges from ecx itself, for the
 *                                         entries named in _SUBJECT only
 * Each entry from the game is one record in the DAH_READABLE_TRACE_LOG format: the
 * ranges and a stack window (0x400 either side of esp) as they were on entry,
 * then every call the cluster made to a routine outside it, with its result and its
 * byte changes, then the ranges after. A port of the whole cluster runs over that
 * (web/headless/tools/jetpack-replay.ts --composed): its own routines call each other
 * and only the recorded calls are answered from the log. The leaves run for real:
 * this records the game, it does not change it. */
#define LF_MAX 32
#define LF_STACK_BELOW 0x400u
#define LF_STACK_ABOVE 0x400u   /* a message lives in the caller's frame, above esp */
static int s_lf_on, s_lf_nentry, s_lf_ninner, s_lf_nsubj;
static uint32_t s_lf_entry[LF_MAX], s_lf_inner[LF_MAX], s_lf_subj_va[LF_MAX], s_lf_subj_off[LF_MAX];
static char s_lf_span[TRACE_PATHS_MAX], s_lf_ecx_span[TRACE_PATHS_MAX];
static int s_lf_nextra;
static uint32_t s_lf_extra_va[LF_MAX];
static char s_lf_extra[LF_MAX][64];
static FILE *s_lf_file;
static pthread_mutex_t s_lf_mu = PTHREAD_MUTEX_INITIALIZER;
static __thread int s_lf_depth;
static __thread uint32_t s_lf_pending_va;
static __thread guest_fn s_lf_pending_tramp;
__thread int g_readable_leaflog;
static uint32_t s_lf_rb[TRACE_RANGES], s_lf_rl[TRACE_RANGES];
static int s_lf_nr;
static uint32_t s_lf_span_total;
static uint8_t s_lf_before[TRACE_SPAN_MAX + LF_STACK_BELOW + LF_STACK_ABOVE],
               s_lf_after[TRACE_SPAN_MAX + LF_STACK_BELOW + LF_STACK_ABOVE];

static int leaflog_is(const uint32_t *set, int n, uint32_t va)
{
    for (int k = 0; k < n; k++) if (set[k] == va) return 1;
    return 0;
}

static int leaflog_parse(const char *env, uint32_t *out)
{
    const char *p = getenv(env);
    int n = 0;
    while (p && *p && n < LF_MAX) {
        char *end;
        out[n++] = (uint32_t)strtoul(p, &end, 0);
        p = (*end == ',') ? end + 1 : end;
        if (end == p && *p != ',') break;
    }
    return n;
}

static void leaflog_init(void)
{
    const char *f = getenv("DAH_READABLE_LEAFLOG");
    if (!f) return;
    s_lf_file = fopen(f, "w");
    if (!s_lf_file) return;
    s_lf_nentry = leaflog_parse("DAH_READABLE_LEAFLOG_ENTRY", s_lf_entry);
    s_lf_ninner = leaflog_parse("DAH_READABLE_LEAFLOG_INNER", s_lf_inner);
    const char *sp = getenv("DAH_READABLE_LEAFLOG_SPAN");
    snprintf(s_lf_span, sizeof s_lf_span, "%s", sp ? sp : "0x100");
    sp = getenv("DAH_READABLE_LEAFLOG_ECX_SPAN");
    snprintf(s_lf_ecx_span, sizeof s_lf_ecx_span, "%s", sp ? sp : "");
    for (const char *p = getenv("DAH_READABLE_LEAFLOG_SUBJECT"); p && *p && s_lf_nsubj < LF_MAX;) {
        char *end;
        s_lf_subj_va[s_lf_nsubj] = (uint32_t)strtoul(p, &end, 0);
        s_lf_subj_off[s_lf_nsubj] = (*end == ':') ? (uint32_t)strtoul(end + 1, &end, 0) : 0;
        s_lf_nsubj++;
        p = (*end == ',') ? end + 1 : end;
        if (!*end || (*end != ',' && *end)) break;
    }
    /* DAH_READABLE_LEAFLOG_EXTRA=0xVA=spec;0xVA=spec: more ranges for one entry only
     * (a message handler's message: "0x4F800=$0:0x10") */
    for (const char *p = getenv("DAH_READABLE_LEAFLOG_EXTRA"); p && *p && s_lf_nextra < LF_MAX;) {
        char *end;
        s_lf_extra_va[s_lf_nextra] = (uint32_t)strtoul(p, &end, 0);
        if (*end != '=') break;
        const char *spec = end + 1, *semi = strchr(spec, ';');
        size_t n = semi ? (size_t)(semi - spec) : strlen(spec);
        if (n >= sizeof s_lf_extra[0]) n = sizeof s_lf_extra[0] - 1;
        memcpy(s_lf_extra[s_lf_nextra], spec, n);
        s_lf_extra[s_lf_nextra][n] = 0;
        s_lf_nextra++;
        p = semi ? semi + 1 : spec + n;
    }
    s_lf_on = 1;
}

/* resolve the ranges for an entry: the subject's span, the ecx span, the stack */
static void leaflog_ranges(uint32_t va, uint32_t ecx, uint32_t esp)
{
    uint32_t subject = ecx;
    int has_subject = 0;
    for (int k = 0; k < s_lf_nsubj; k++)
        if (s_lf_subj_va[k] == va) { subject = GUEST_U32(ecx + s_lf_subj_off[k]); has_subject = 1; }
    s_lf_nr = 0; s_lf_span_total = 0;
    const char *extra = "";
    for (int k = 0; k < s_lf_nextra; k++) if (s_lf_extra_va[k] == va) extra = s_lf_extra[k];
    const char *specs[3] = { s_lf_span, s_lf_ecx_span, extra };
    const uint32_t bases[3] = { subject, ecx, ecx };
    for (int q = 0; q < 3; q++) {
        if (!specs[q][0] || !bases[q]) continue;
        if (q == 1 && !has_subject) continue;   /* the ecx span describes those entries only */
        snprintf(s_tr_paths, sizeof s_tr_paths, "%s", specs[q]);
        uint32_t keep = s_tr_frame;
        s_tr_frame = 0;
        trace_ranges(bases[q], esp);
        s_tr_frame = keep;
        for (int r = 0; r < s_tr_nr; r++) {
            if (s_lf_nr >= TRACE_RANGES - 1 || s_lf_span_total + s_tr_rl[r] > TRACE_SPAN_MAX) {
                static int warned;
                if (!warned) {
                    warned = 1;
                    fprintf(stderr, "Warning: DAH_READABLE_LEAFLOG: ranges left out (over %d ranges or "
                                    "0x%X bytes); the log does not hold them\n", TRACE_RANGES - 1, TRACE_SPAN_MAX);
                }
                break;
            }
            s_lf_rb[s_lf_nr] = s_tr_rb[r]; s_lf_rl[s_lf_nr] = s_tr_rl[r]; s_lf_nr++;
            s_lf_span_total += s_tr_rl[r];
        }
    }
    s_lf_rb[s_lf_nr] = esp - LF_STACK_BELOW; s_lf_rl[s_lf_nr] = LF_STACK_BELOW + LF_STACK_ABOVE; s_lf_nr++;
    s_lf_span_total += LF_STACK_BELOW + LF_STACK_ABOVE;
}

static void leaflog_save(uint8_t *dst)
{
    for (int r = 0; r < s_lf_nr; r++) { memcpy(dst, GUEST(uint8_t, s_lf_rb[r]), s_lf_rl[r]); dst += s_lf_rl[r]; }
}

uint32_t readable_leaflog_call(uint32_t va, uint32_t ecx, uint32_t edx, unsigned nargs,
                               const uint32_t *args)
{
    if (leaflog_is(s_lf_inner, s_lf_ninner, va) || leaflog_is(s_lf_entry, s_lf_nentry, va))
        return guest_call_raw(va, ecx, edx, nargs, args);   /* inside the cluster */
    /* a leaf: run it for real, with the recording off inside it */
    int top0 = g_fp_top;
    leaflog_save(s_lf_before);
    g_readable_leaflog = 0;
    uint32_t eax = guest_call_raw(va, ecx, edx, nargs, args);
    g_readable_leaflog = 1;
    leaflog_save(s_lf_after);
    const int pushed = g_fp_top == ((top0 + 7) & 7);
    double st = g_fp_stack[g_fp_top & 7];
    uint64_t stb;
    memcpy(&stb, &st, 8);
    fprintf(s_lf_file, "C %08X %08X", va, ecx);
    for (unsigned j = 0; j < TRACE_ARGS; j++) fprintf(s_lf_file, " %08X", j < nargs ? args[j] : 0u);
    fprintf(s_lf_file, " %08X %d %016llX", eax, pushed, (unsigned long long)(pushed ? stb : 0));
    for (uint32_t b = 0; b < s_lf_span_total;) {
        if (s_lf_before[b] == s_lf_after[b]) { b++; continue; }
        uint32_t e = b;
        while (e < s_lf_span_total && s_lf_before[e] != s_lf_after[e]) e++;
        fprintf(s_lf_file, " %X:", b);
        hex_out(s_lf_file, s_lf_after + b, e - b);
        b = e;
    }
    fputc('\n', s_lf_file);
    return eax;
}

static void leaflog_entry_tramp(void)
{
    const uint32_t va = s_lf_pending_va;
    const guest_fn glue = s_lf_pending_tramp;
    const uint32_t ecx = g_ecx, esp = g_esp;
    uint32_t a[8];
    if (pthread_mutex_trylock(&s_lf_mu) != 0) { glue(); return; }   /* one thread at a time */
    for (int k = 0; k < 8; k++) a[k] = GUEST_U32(esp + 4u + 4u * (uint32_t)k);
    leaflog_ranges(va, ecx, esp);
    fprintf(s_lf_file, "T %08X %08X %08X", va, ecx, esp);
    for (int k = 0; k < 8; k++) fprintf(s_lf_file, " %08X", a[k]);
    fprintf(s_lf_file, " 0\n");
    leaflog_save(s_lf_before);
    {
        uint32_t o = 0;
        for (int r = 0; r < s_lf_nr; r++) {
            fprintf(s_lf_file, "G %08X %X ", s_lf_rb[r], s_lf_rl[r]);
            hex_out(s_lf_file, s_lf_before + o, s_lf_rl[r]);
            fputc('\n', s_lf_file);
            o += s_lf_rl[r];
        }
    }
    s_lf_depth++;
    g_readable_leaflog = 1;
    glue();
    g_readable_leaflog = 0;
    s_lf_depth--;
    /* the ranges are where they were on entry; esp has moved by the callee's pops */
    leaflog_save(s_lf_after);
    fprintf(s_lf_file, "P ");
    hex_out(s_lf_file, s_lf_after, s_lf_span_total);
    fprintf(s_lf_file, "\nQ ");
    hex_out(s_lf_file, GUEST(uint8_t, esp + 4u), 0x40);
    fprintf(s_lf_file, "\nE\n");
    fflush(s_lf_file);
    pthread_mutex_unlock(&s_lf_mu);
}

guest_fn dah_readable_lookup(uint32_t va)
{
    int i;

    if (s_mode < 0)
        init_mode();             /* first call is on the boot thread, single-threaded */
    if (s_mode == MODE_OFF || s_mode == MODE_REPLAY)
        return 0;           /* replay: callees run the lifted code */
    if (s_tr_record && s_tr_depth == 0) {   /* a direct call of the routine under trace */
        s_tr_pending_va = va;
        return trace_rec_tramp;
    }
    i = routine_index(va);
    if (s_mode == MODE_CAPTURE && (i < 0 || !s_enabled[i])) {
        extern guest_fn dah_replay_capture_lookup(uint32_t va);   /* replay.c */
        return dah_replay_capture_lookup(va);
    }
    if (i >= 0 && s_enabled[i] && s_lf_on && s_lf_depth == 0 && leaflog_is(s_lf_entry, s_lf_nentry, va)) {
        s_lf_pending_va = va;
        s_lf_pending_tramp = k_tramps[i];
        return leaflog_entry_tramp;
    }
    return (i >= 0 && s_enabled[i]) ? k_tramps[i] : 0;
}

/* For src/readable/replay.c: the table, and which entries DAH_READABLE_ONLY enabled. */
const ReadableRoutine *dah_readable_routine_at(int i) { return &k_routines[i]; }
int dah_readable_routine_count(void) { return N_ROUTINES; }
int dah_readable_enabled(int i) { if (s_mode < 0) init_mode(); return s_enabled[i]; }

/* DAH_READABLE=replay: main.c calls this once the kernel and memory are up, before
 * the title starts, and exits with its status (replay.c). */
int dah_readable_replay_main(void);
int dah_readable_replay_if_asked(void)
{
    const char *m = getenv("DAH_READABLE");
    if (!m || strcmp(m, "replay")) return -1;
    if (s_mode < 0) init_mode();
    return dah_readable_replay_main();
}

/* For the window-close path, which _exits and skips atexit. */
void dah_readable_summary(void)
{
    if (s_mode > MODE_OFF)
        print_summary("final");
}
