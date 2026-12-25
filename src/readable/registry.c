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
#include <sys/mman.h>
#include <unistd.h>
#include <time.h>

/* The lifted reference versions. */
void sub_000D54A0(void);
void sub_000D4260(void);
void sub_000D4290(void);
void sub_000D42C0(void);
void sub_000D4300(void);
void sub_000D4350(void);
void sub_0010E290(void);
void sub_000E3430(void); void resources_glue_object_share(void); int resources_writes_object_share(GuestRange *, int); int resources_writes_decline(GuestRange *, int);
void sub_000E3540(void); void resources_glue_object_make(void);
void sub_000E3650(void); void resources_glue_shared_object_copy(void); int resources_writes_shared_object_copy(GuestRange *, int);
void sub_000E3320(void); void resources_glue_object_state_copy(void);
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
void sub_0005CA70(void); void arrays_glue_erase_range_28(void); int arrays_writes_erase_range_28(GuestRange *, int);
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
void sub_00135EA0(void);
void sub_00136080(void); void small_glue_ray_may_hit_part(void); int small_writes_arg0_byte(GuestRange *, int);
void sub_000C0A60(void);
void sub_000F9270(void);
void sub_000F9020(void); void containers_glue_pair_set_drain(void); int small_writes_decline(GuestRange *, int);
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
void sub_0001E3A0(void); void small_glue_dword_pair_set(void); int small_writes_dword_pair(GuestRange *, int);
void sub_001046E0(void); void small_glue_handle_top_flag_set(void);
void sub_000E2800(void); void lists_glue_owner_release_links(void); int lists_writes_owner_release_links(GuestRange *, int);
void sub_000E5220(void); void lists_glue_set_release_links_of_kind(void); int lists_writes_set_release_links_of_kind(GuestRange *, int);
void sub_000B4B08(void); void lists_glue_list_record_update(void); int lists_writes_list_record_update(GuestRange *, int);
void sub_000B4863(void); void memory_glue_system_heap_join(void); int memory_writes_system_heap_join(GuestRange *, int);
void sub_0004B610(void); void lists_glue_mark_subtree_flag20(void); int lists_writes_mark_subtree_flag20(GuestRange *, int);
void sub_000D9F50(void); void classes_glue_construct_233980(void); int classes_writes_construct_233980(GuestRange *, int);
void sub_000DEC80(void); void classes_glue_named_list_object_construct(void); int classes_writes_named_list_object_construct(GuestRange *, int);
void sub_000B0B50(void); void classes_glue_construct_vec3_pair(void); int classes_writes_construct_vec3_pair(GuestRange *, int);
void sub_0010E790(void); void arrays_glue_map_insert_if_absent(void); int arrays_writes_map_insert_if_absent(GuestRange *, int);
void sub_000D9510(void); void classes_glue_construct_named_object(void); int classes_writes_construct_named_object(GuestRange *, int);
void sub_000D9A30(void); void classes_glue_construct_callstack_object(void); int classes_writes_construct_callstack_object(GuestRange *, int);
void sub_000D7540(void); void classes_glue_error_object_construct(void); int classes_writes_error_object_construct(GuestRange *, int);
void sub_000DA9A0(void); void memstr_glue_copy_colon_or_prefixed(void); int memstr_writes_copy_colon_or_prefixed(GuestRange *, int);
void sub_000FD630(void); void lists_glue_list_44_find_2c_alias(void);
void sub_00089A10(void); void small_glue_global_265a48(void);
void sub_000B7950(void); void geometry_glue_bounds_object_init(void); int geometry_writes_bounds_object_init(GuestRange *, int);
void sub_000C3430(void); void containers_glue_pair_holder_take(void); int containers_writes_pair_holder_take(GuestRange *, int);
void sub_00136330(void); void containers_glue_packed_code(void);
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
void sub_0011A390(void); void lists_glue_chain_release_all(void); int lists_writes_chain_release_all(GuestRange *, int);
void sub_000FC120(void); void containers_glue_ease_blend_step(void); int containers_writes_ease_blend_step(GuestRange *, int);
void sub_00092A40(void); void rng_glue_spread_list_fill(void); int rng_writes_spread_list_fill(GuestRange *, int);
void sub_000951B0(void); void containers_glue_timed_list_age(void); int containers_writes_timed_list_age(GuestRange *, int);
void sub_0003C2F0(void); void lists_glue_id_timer_list_age(void); int lists_writes_id_timer_list_age(GuestRange *, int);
void sub_000C82D0(void); void geometry_glue_mat3_transform3_transposed(void);
void sub_000C8380(void); void geometry_glue_mat3_change_frame(void);
void sub_0006F340(void); void small_glue_stored_float_compare(void);
void sub_0018D070(void); void matrix_glue_quat_scale_to_unit_xyz(void); int matrix_writes_arg0_vec4(GuestRange *, int);
void sub_000B7370(void); void nodes_glue_construct_extent_node(void);
void sub_001A16F0(void); void containers_glue_keyed_span(void); int containers_writes_arg0_slot(GuestRange *, int);
void sub_001A1740(void); void containers_glue_wide_keyed_span(void);
void sub_001A1790(void); void containers_glue_key_list_span(void);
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
void sub_0012C3E0(void); void small_glue_offset_body_position(void); int small_writes_offset_body_position(GuestRange *, int);
void sub_000112D0(void); void small_glue_actor_member_current(void); int small_writes_none(GuestRange *, int);
void sub_00135620(void); void small_glue_forward_to_held(void); int small_writes_forward_to_held(GuestRange *, int);
void sub_001327F0(void); void small_glue_kept_body_position(void); int small_writes_kept_body_position(GuestRange *, int);
void sub_0012BA20(void); void small_glue_character_feet(void); int small_writes_character_feet(GuestRange *, int);
void sub_0012BA80(void); void small_glue_character_put_feet(void);
void sub_00124980(void); void small_glue_body_pair_position(void); int small_writes_body_pair_position(GuestRange *, int);
void sub_001249E0(void); void small_glue_body_pair_orientation(void); int small_writes_body_pair_orientation(GuestRange *, int);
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
void sub_000909C0(void);
void sub_00052ED0(void);
void sub_00080740(void);
void sub_00139490(void);
void sub_001394B0(void);
void sub_00139450(void);
void sub_00139410(void);
void sub_00139270(void);
void sub_00013F60(void);
void sub_000D41B0(void);
void sub_00168600(void); void vecmath_glue_lanes_above_threshold(void); int vecmath_writes_arg2_word(GuestRange *, int);
void sub_00168640(void); void vecmath_glue_vec4_inverse_sqrt_lanes(void);
void sub_000D4960(void); void vecmath_glue_vec4_multiply_lanes(void);
void sub_00050EA0(void); void vecmath_glue_heading_set(void); int vecmath_writes_heading_set(GuestRange *, int);
void sub_000D5A00(void);
void sub_0009E310(void);
void sub_0002FB70(void);
void sub_000836E0(void);
void sub_00111BD0(void);
void sub_00011C50(void);
void sub_000D8120(void);
void sub_000D8160(void);
void sub_00089840(void);
void sub_00132020(void);
void sub_00132050(void);
void sub_000D8330(void);
void sub_000DA760(void);
void sub_0006B710(void);
void sub_000D8660(void);
void sub_000D87A0(void);
void sub_00167810(void); void matrix_glue_line_pair_closest(void); int matrix_writes_line_pair_closest(GuestRange *, int);
void sub_00093C10(void); void lists_glue_tracked_object_init(void); int lists_writes_tracked_object_init(GuestRange *, int);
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
void sub_0010F880(void); void vecmath_glue_look_sets_sample(void); int vecmath_writes_look_sets_sample(GuestRange *, int);
void sub_001147E0(void); void vecmath_glue_track_player_advance(void); int vecmath_writes_track_player_advance(GuestRange *, int);
void sub_0017BD70(void); void vecmath_glue_sincos_table_fill(void); int vecmath_writes_sincos_table_fill(GuestRange *, int);
void sub_00092B20(void); void vecmath_glue_orient_ring3_update(void); int vecmath_writes_orient_ring3_update(GuestRange *, int);
void sub_00034140(void); void geometry_glue_orient_tween_update(void); int geometry_writes_orient_tween_update(GuestRange *, int);
void sub_0003B270(void); void geometry_glue_swing_parts_update(void); int geometry_writes_swing_parts_update(GuestRange *, int);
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
void sub_0011D650(void); void lists_glue_pool_take_clear(void); int lists_writes_pool_take_clear(GuestRange *, int);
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
void sub_000E47D0(void); void arrays_glue_owned_vector_erase(void);
void sub_000E4850(void); void arrays_glue_doomed_destroy(void);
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
void sub_000D3AA0(void); void objects_glue_delayed_request_update(void); int objects_writes_delayed_request_update(GuestRange *, int);
void sub_000D2280(void); void objects_glue_slot_handover_update(void); int objects_writes_slot_handover_update(GuestRange *, int);
void sub_000D0A60(void); void objects_glue_sounds_step(void);
void sub_000D1BA0(void); void objects_glue_pools_call_sounding(void);
void sub_000F2850(void); void matrix_glue_placed_node_update_world(void); int matrix_writes_placed_node_update_world(GuestRange *, int);
void sub_000D55D0(void); void vecmath_glue_quat_from_axis_angle(void); int vecmath_writes_quat_from_axis_angle(GuestRange *, int);
void sub_000D54E0(void); void vecmath_glue_quat_between_directions(void); int vecmath_writes_quat_between_directions(GuestRange *, int);
void sub_000D6370(void); void vecmath_glue_matrix_along_direction(void);
void sub_0010EE10(void); void vecmath_glue_angle_turn_between(void); int vecmath_writes_angle_turn_between(GuestRange *, int);
void sub_00107A90(void); void matrix_glue_object_composed_matrix(void); int matrix_writes_object_composed_matrix(GuestRange *, int);
void sub_001078C0(void); void animation_glue_object_record_for_key(void);
void sub_0010EF50(void); void vecmath_glue_spherical_to_vec3(void); int vecmath_writes_spherical_to_vec3(GuestRange *, int);
void sub_0010EFB0(void); void vecmath_glue_step_towards(void);
void sub_00168690(void); void vecmath_glue_vec4_replace_below(void); int vecmath_writes_vec4_replace_below(GuestRange *, int);
void sub_000D03C0(void); void objects_glue_object_pool_construct(void); int objects_writes_object_pool_construct(GuestRange *, int);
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
void sub_00037230(void); void small_glue_dword_clear_indirect(void);
void sub_0006ACF0(void); void small_glue_global_2487a8_flag_set(void); int small_writes_global_2487a8_flag(GuestRange *, int);
void sub_0006AD00(void); void small_glue_global_2487a8_flag_clear(void);
void sub_001226E0(void); void small_glue_global_2867f4_bit1_set(void); int small_writes_global_2867f4(GuestRange *, int);
void sub_001226F0(void); void small_glue_global_2867f4_bit1_clear(void);
void sub_001AA1C0(void); void small_glue_dword_copy_to_14(void); int leaves_writes_ecx_14_4(GuestRange *, int);
void sub_001A9880(void); void small_glue_count_leading_sentinels(void);
void sub_0007B9C0(void); void objects_glue_flagged_tree_notify(void); int objects_writes_flagged_tree_notify(GuestRange *, int);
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
void sub_0011D560(void); void arrays_glue_sorted_dword_insert(void); int arrays_writes_sorted_dword_insert(GuestRange *, int);
void sub_0010E720(void); void arrays_glue_dword_vector_insert(void); int arrays_writes_dword_vector_insert(GuestRange *, int);
void sub_000CEEE0(void); void arrays_glue_scale_lookup(void); int arrays_writes_scale_lookup(GuestRange *, int);
void sub_001A72F0(void); void geometry_glue_vec3_minmax_accum(void); int geometry_writes_vec3_minmax(GuestRange *, int);
void sub_000D8850(void);
void sub_00111590(void);
void sub_00111620(void);
void sub_0006C500(void); void containers_glue_construct_22b658(void); int containers_writes_construct_22b658(GuestRange *, int);
void sub_000BAF50(void);
void sub_000804A0(void); void objects_glue_object_class_check_unless_flagged(void);
void sub_001083F0(void); void objects_glue_helper_terms_total(void);
void sub_00104760(void); void objects_glue_forward_to_held_object(void); int objects_writes_forward_to_held_object(GuestRange *, int);
void sub_00019F90(void); void objects_glue_prop_parts_step(void);
void sub_00011860(void); void objects_glue_character_animation_step(void);
void sub_000428F0(void); void objects_glue_prop_looks_step(void); int objects_writes_prop_looks_step(GuestRange *, int);
void sub_0008D650(void); void objects_glue_character_group_update(void);
void sub_0008D200(void); void objects_glue_creature_message(void);
void sub_0002EBB0(void); void objects_glue_frame_group_after_physics(void);
void sub_0002EBE0(void); void objects_glue_frame_group_step(void);
void sub_0002EC20(void); void objects_glue_frame_group_update(void);
void sub_000760C0(void); void objects_glue_polled_objects_poll(void);
void sub_00043C20(void); void objects_glue_view_change_note(void);
void sub_001095A0(void); void objects_glue_object_event_play(void);
void sub_00113CB0(void); void objects_glue_started_effect_goes_on(void); int objects_writes_started_effect_goes_on(GuestRange *, int);
void sub_00113E00(void); void objects_glue_mode_name(void);
void sub_00111520(void); void objects_glue_based_value_give(void);
void sub_00101730(void); void objects_glue_ring_objects_tick(void);
void sub_001048E0(void); void objects_glue_world_game_step(void);
void sub_0009B7E0(void); void objects_glue_weapon_looks_step(void);
void sub_0001E300(void); void objects_glue_body_after_physics(void);
void sub_00111A80(void); void objects_glue_probe_move(void);
void sub_000A7790(void); void objects_glue_ray_aim(void);
void sub_00081B70(void); void objects_glue_placement_turn(void);
void sub_00104710(void); void objects_glue_handle_change_flags(void);
void sub_0004A320(void); void objects_glue_held_object_call(void);
void sub_00104720(void); void objects_glue_handle_move_object(void);
void sub_001047D0(void); void objects_glue_handle_call_11be20(void);
void sub_0010C0F0(void); void objects_glue_attached_items_call(void);
void sub_0003AEF0(void); void objects_glue_character_effect_follow(void);
void sub_000DB0E0(void); void objects_glue_kept_routine_call(void);
void sub_000D2E50(void); void objects_glue_as_resource_manager(void);
void sub_000D2480(void); void objects_glue_voice_forget(void);
void sub_000D2410(void); void objects_glue_sound_object_finish(void);
void sub_000DB450(void); void objects_glue_manager_step(void);
void sub_000DAA50(void); void objects_glue_lua_file_open(void);
void sub_000DAA70(void); void objects_glue_lua_file_close(void); int objects_writes_lua_file_close(GuestRange *, int);
void sub_00108260(void); void objects_glue_prop_body_make(void);
void sub_001066B0(void); void objects_glue_prop_late_step(void);
void sub_0008C240(void); void objects_glue_object_do_b4_while_alive(void);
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
void sub_000139B0(void); void objects_glue_character_after_physics_4(void);
void sub_00012240(void); void objects_glue_body_owner_test(void);
void sub_00011380(void); void objects_glue_character_steps_normally(void);
void sub_00016EA0(void); void objects_glue_character_body_is_of_four(void);
void sub_00016E80(void); void objects_glue_character_body_is_singled_out(void);
void sub_00017480(void); void objects_glue_actor_description_value(void);
void sub_0001AF80(void); void objects_glue_behaviour_actor_description(void);
void sub_0001BFE0(void); void objects_glue_timed_behaviour_step(void); int objects_writes_timed_behaviour_step(GuestRange *, int);
void sub_000817C0(void);
void sub_00082550(void);
void sub_000CE640(void);
void sub_00035020(void);
void sub_000CFCE0(void);
void sub_000D2200(void); void objects_glue_slot_take_or_release(void); int objects_writes_slot_take_or_release(GuestRange *, int);
void sub_000CFD00(void);
void sub_000D0190(void); void objects_glue_positioned_handle_set(void); int objects_writes_positioned_handle_set(GuestRange *, int);
void sub_000E27D0(void);
void sub_0011F020(void); void objects_glue_object_nodes_update(void); int objects_writes_decline(GuestRange *, int);
void sub_0011D060(void); void objects_glue_effect_parts_update(void);
void sub_000CFB50(void);
void sub_0003A510(void);
void sub_000B8320(void);
void sub_000C7E80(void);
void sub_00055CF0(void);
void sub_000D41C0(void);
void sub_000D41E0(void);
void sub_000D4210(void);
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
void sub_0010E3F0(void);
void sub_00109F70(void);
void sub_00029B30(void);
void sub_000DAAF0(void);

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
void sub_0008C190(void); void small_glue_type_flag_3_clear(void);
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
void sub_00062530(void); void abilities_glue_as_pk_ability(void);
void sub_00053FB0(void); void abilities_glue_as_steered_ability(void);
void sub_00053FD0(void); void abilities_glue_as_stick_mover(void);
void sub_00081A30(void); void abilities_glue_is_of_kind_684ceb37(void);
void sub_00081A50(void); void abilities_glue_is_of_kind_00679937(void);
void abilities_glue_as_kind_1975bced(void); void abilities_glue_as_kind_54473a6e(void); void abilities_glue_as_kind_6e347c52(void);
void sub_000112E0(void); void abilities_glue_sub_0x110_field_18(void);
void sub_0001E330(void); void sub_0001E3C0(void); void damage_glue_best_slot_offer(void); int damage_writes_best_slot_offer(GuestRange *, int);
void damage_glue_tagged_reset(void); int damage_writes_tagged_reset(GuestRange *, int);
void sub_0001E6D0(void); void damage_glue_best_slot_forget_offered(void); int damage_writes_best_slot_forget_offered(GuestRange *, int);
void sub_000DA4D0(void); void memory_glue_heap_alloc(void); int memory_writes_heap_alloc(GuestRange *, int);
void sub_000D97F0(void); void memory_glue_heap_alloc_or_grow(void); int memory_writes_heap_alloc_or_grow(GuestRange *, int);
void sub_000D98A0(void); void memory_glue_heap_construct_with_region(void); int memory_writes_heap_construct_with_region(GuestRange *, int);
void sub_0006B6F0(void); void memory_glue_heap_alloc_16(void); int memory_writes_heap_alloc_16(GuestRange *, int);
void sub_000B9F30(void); void memory_glue_vector_reserve(void); int memory_writes_vector_reserve(GuestRange *, int);
void sub_000B9FA0(void); void memory_glue_vector_reserve_double(void); int memory_writes_vector_reserve_double(GuestRange *, int);
void sub_000BC370(void); void memory_glue_vector_push(void); int memory_writes_vector_push(GuestRange *, int);
void sub_00181520(void); void memory_glue_vector_manager_alloc(void); int memory_writes_vector_manager_alloc(GuestRange *, int);
void sub_000DA8B0(void); void memory_glue_heap_alloc_fixed(void); int memory_writes_heap_alloc_fixed(GuestRange *, int);
void sub_00038120(void); void memory_glue_dword_vector_init(void); int memory_writes_dword_vector_init(GuestRange *, int);
void sub_00095220(void); void memory_glue_triple_vector_init(void); int memory_writes_triple_vector_init(GuestRange *, int);
void sub_0005A200(void); void memory_glue_record_table_init(void); int memory_writes_record_table_init(GuestRange *, int);
void sub_00039020(void); void memory_glue_keyed_dword_vector_init(void); int memory_writes_keyed_dword_vector_init(GuestRange *, int);
void sub_000896C0(void); void memory_glue_class_22e94c_init(void); int memory_writes_class_22e94c_init(GuestRange *, int);
void sub_0008DBB0(void); void memory_glue_class_22eddc_init(void); int memory_writes_class_22eddc_init(GuestRange *, int);
void sub_00097140(void); void memory_glue_triple_vector_pair_create(void); int memory_writes_triple_vector_pair_create(GuestRange *, int);
void sub_000E4770(void); void memory_glue_vector_table_init(void); int memory_writes_vector_table_init(GuestRange *, int);
void sub_00108F20(void); void memory_glue_object_108f20_init(void); int memory_writes_object_108f20_init(GuestRange *, int);
void sub_0001EB70(void); void memory_glue_class_227378_init(void); int memory_writes_class_227378_init(GuestRange *, int);
void sub_000C70B0(void); void memory_glue_one_list_append(void); int memory_writes_one_list_append(GuestRange *, int);
void sub_000BB160(void); void memory_glue_fourth_list_append(void); int memory_writes_fourth_list_append(GuestRange *, int);
void sub_000BB1A0(void); void memory_glue_third_list_append(void); int memory_writes_third_list_append(GuestRange *, int);
void sub_000BBB70(void); void memory_glue_third_list_close_up(void); int memory_writes_third_list_close_up(GuestRange *, int);
void sub_000BBC50(void); void memory_glue_three_lists_close_up(void); int memory_writes_three_lists_close_up(GuestRange *, int);
void sub_000BB1E0(void); void memory_glue_second_list_append(void); int memory_writes_second_list_append(GuestRange *, int);
void sub_000BB220(void); void memory_glue_first_list_append(void); int memory_writes_first_list_append(GuestRange *, int);
void sub_00132310(void); void memory_glue_entity_holder_take_listener(void); int memory_writes_entity_holder_take_listener(GuestRange *, int);
void sub_000C35C0(void); void memory_glue_keyed_pairs_add(void); int memory_writes_keyed_pairs_add(GuestRange *, int);
void sub_000C3550(void); void memory_glue_keyed_pairs_copy(void); int memory_writes_keyed_pairs_copy(GuestRange *, int);
void sub_000C4640(void); void memory_glue_body_group_add(void); int memory_writes_body_group_add(GuestRange *, int);
void sub_000BB0A0(void); void memory_glue_search_clear_forward(void); int memory_writes_search_clear_forward(GuestRange *, int);
void sub_000BB050(void); void memory_glue_search_clear_88(void); int memory_writes_search_clear_88(GuestRange *, int);
void sub_000BB000(void); void memory_glue_search_clear_94(void); int memory_writes_search_clear_94(GuestRange *, int);
void sub_00097600(void); void memory_glue_vector_ensure_capacity(void); int memory_writes_vector_ensure_capacity(GuestRange *, int);
void sub_00063B40(void); void memory_glue_triple_vector_ensure_capacity(void); int memory_writes_triple_vector_ensure_capacity(GuestRange *, int);
void sub_00064270(void); void memory_glue_triple_vector_open_gap(void); int memory_writes_triple_vector_open_gap(GuestRange *, int);
void sub_000D8970(void); void memory_glue_quad_vector_open_gap(void); int memory_writes_quad_vector_open_gap(GuestRange *, int);
void sub_000CB8E0(void); void memory_glue_vector8_ensure_capacity(void); int memory_writes_vector8_ensure_capacity(GuestRange *, int);
void sub_000CBA30(void); void memory_glue_vector2_ensure_capacity(void); int memory_writes_vector2_ensure_capacity(GuestRange *, int);
void sub_000CB970(void); void memory_glue_vector18_ensure_capacity(void); int memory_writes_vector18_ensure_capacity(GuestRange *, int);
void sub_000CBDC0(void); void memory_glue_vector8_gap_open(void); int memory_writes_vector8_gap_open(GuestRange *, int);
void sub_000CBE80(void); void memory_glue_vector18_gap_open(void); int memory_writes_vector18_gap_open(GuestRange *, int);
void sub_000E46F0(void); void memory_glue_owned_vector_ensure_capacity(void); int memory_writes_owned_vector_ensure_capacity(GuestRange *, int);
void sub_0005C370(void); void memory_glue_vector_shift_insert(void); int memory_writes_vector_shift_insert(GuestRange *, int);
void sub_00129840(void); void memory_glue_owned_vector_open_gap(void); int memory_writes_owned_vector_open_gap(GuestRange *, int);
void sub_00095D50(void); void memory_glue_word_vector_insert_run(void);
void sub_00049F60(void); void memory_glue_vector_9c_append(void); int memory_writes_vector_9c_append(GuestRange *, int);
void sub_00089640(void); void memory_glue_vector_04_append(void); int memory_writes_vector_04_append(GuestRange *, int);
void sub_00095DC0(void); void memory_glue_vector_append_at(void); int memory_writes_vector_append_at(GuestRange *, int);
void sub_00095EE0(void); void memory_glue_record_keeper_add(void);
void sub_0002FDD0(void); void memory_glue_vector_append_from(void);
void sub_00038A20(void); void memory_glue_vector_insert_at(void); int memory_writes_vector_insert_at(GuestRange *, int);
void sub_0006EA40(void); void memory_glue_vector_insert_range(void); int memory_writes_vector_insert_range(GuestRange *, int);
void sub_000F8B50(void); void memory_glue_node_run_release(void); int memory_writes_node_run_release(GuestRange *, int);
void sub_0002EB60(void); void memory_glue_node_run_release_c(void); int memory_writes_node_run_release_c(GuestRange *, int);
void sub_001226A0(void); void sub_00122910(void); void sub_00122780(void); void sub_00122AB0(void); void sub_00122850(void); void sub_00122B00(void);
void sub_00122760(void); void movie_glue_draw(void); int movie_writes_decline(GuestRange *, int);
void movie_glue_is_playing(void); void movie_glue_lua_is_playing(void); void movie_glue_full_screen(void); void movie_glue_lua_full_screen(void);
void movie_glue_stop(void); void movie_glue_lua_stop(void);
void sub_00063320(void); void sub_00063510(void); void sub_00063580(void);
void progression_glue_step(void); void progression_glue_event(void); void progression_glue_name(void);
int progression_writes_decline(GuestRange *, int);
void sub_000A0120(void); void targeting_glue_candidate_ok(void); int targeting_writes_candidate_ok(GuestRange *, int);
void sub_000991A0(void); void sub_00097C90(void); void sub_00098050(void); void sub_00099120(void);
void sub_000A0480(void); void powers_glue_lock_recently_active(void); int powers_writes_lock_recently_active(GuestRange *, int);
void sub_00082310(void); void powers_glue_mover_wanted_heading(void); int powers_writes_mover_wanted_heading(GuestRange *, int);
void sub_0009D230(void); void powers_glue_charged_ability_message(void);
void sub_0004F6B0(void); void sub_0009A6C0(void); void sub_0009A760(void); void sub_00097D70(void);
void sub_0009A420(void); void powers_glue_lock_any_ability_has_target(void); int powers_writes_lock_any_ability_has_target(GuestRange *, int);
void sub_000A19F0(void); void sub_000A1A30(void); void sub_00098FA0(void); void sub_000A3C90(void);
void sub_000A1320(void); void powers_glue_scan_target_handle(void); int powers_writes_scan_target_handle(GuestRange *, int);
void sub_000A3750(void); void powers_glue_creature_ability_target(void);
void sub_000A5800(void); void powers_glue_pk_ability_target(void); int powers_writes_ability_target_found(GuestRange *, int);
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
void sub_00058750(void); void movement_glue_hold_body_is_supported(void); int movement_writes_hold_body_is_supported(GuestRange *, int);
void sub_00058730(void); void movement_glue_hold_body_before_step(void);
void sub_00058B80(void); void movement_glue_hold_states_step(void);
void sub_0004EE40(void); void movement_glue_companion_follow(void);
void sub_0008E4E0(void); void movement_glue_hover_engine_sound(void);
void sub_00082250(void); void movement_glue_mover_velocity(void); int movement_writes_mover_velocity(GuestRange *, int);
void sub_00082270(void); void movement_glue_mover_set_velocity(void);
void sub_00012130(void); void movement_glue_body_owner_velocity(void); int movement_writes_body_owner_velocity(GuestRange *, int);
void sub_0008E320(void); void movement_glue_mover_measure_ground_speed(void); int movement_writes_mover_measure_ground_speed(GuestRange *, int);
void movement_glue_owner_horiz_speed(void); void movement_glue_owner_steer(void); void movement_glue_owner_apply(void); void movement_glue_owner_lift(void);
void sub_0004F5C0(void);
void sub_00094180(void); void sub_00094A90(void); void sub_00094170(void); void sub_00094AE0(void);
void emitters_glue_update_one(void); void emitters_glue_update(void); void emitters_glue_arm_one(void); void emitters_glue_arm(void);
void sub_00121AE0(void); void emitters_glue_particles_start_at_point(void); int emitters_writes_particles_start(GuestRange *, int);
void sub_00121860(void); void emitters_glue_particles_start_on_ring(void);
void sub_0011F100(void); void emitters_glue_particle_stream_count(void); int emitters_writes_particle_stream_count(GuestRange *, int);
void sub_0011FA30(void); void emitters_glue_quad_particles_step(void); int emitters_writes_quad_particles_step(GuestRange *, int);
void sub_0011E8E0(void); void emitters_glue_solid_particles_step(void); int emitters_writes_solid_particles_step(GuestRange *, int);
void sub_0011F5E0(void); void emitters_glue_quad_particles_make(void); int emitters_writes_quad_particles_make(GuestRange *, int);
int emitters_writes_update_one(GuestRange *, int); int emitters_writes_update(GuestRange *, int); int emitters_writes_arm_one(GuestRange *, int); int emitters_writes_arm(GuestRange *, int);
void sub_00028220(void); void sub_0004F470(void); void sub_0004F4C0(void);
void anim_channels_glue_progress(void); void anim_channels_glue_clip_duration(void); void anim_channels_glue_set_rate(void);
int anim_channels_writes_none(GuestRange *, int); int anim_channels_writes_set_rate(GuestRange *, int);
void sub_001095C0(void); void attach_glue_follow_node(void); int attach_writes_follow_node(GuestRange *, int);
void sub_000A2B70(void); void attach_glue_follow_plainly(void);
void sub_00086150(void); void attach_glue_follow_with_body(void);
void sub_000954D0(void); void resources_glue_find_c1927c00(void); int resources_writes_none(GuestRange *, int);
void sub_000D1870(void); void resources_glue_find_1520e7af(void);
void sub_00110570(void); void resources_glue_id_table_lookup(void);
void sub_000AF860(void); void resources_glue_numbered_resource_next(void); int resources_writes_numbered_resource_next(GuestRange *, int);
void sub_000DE840(void); void resources_glue_touch(void); int resources_writes_decline(GuestRange *, int);
void sub_000DB1A0(void); void resources_glue_data_for(void);
void sub_000DCDE0(void); void resources_glue_file_read_ended(void);
void sub_0019FDD0(void); void resources_glue_touch_current(void); int resources_writes_touch_current(GuestRange *, int);
void sub_000B9CB0(void); void memory_glue_shared_string_free(void); int memory_writes_shared_string_free(GuestRange *, int);
void sub_000B9C70(void); void memory_glue_string_duplicate(void); int memory_writes_string_duplicate(GuestRange *, int);
void sub_000BCA80(void); void memory_glue_scratch_array_construct(void); int memory_writes_scratch_array_construct(GuestRange *, int);
void sub_000BCB10(void); void memory_glue_scratch_array_destroy(void); int memory_writes_scratch_array_destroy(GuestRange *, int);
void sub_000C49E0(void); void memory_glue_scratch48_array_construct(void); int memory_writes_scratch48_array_construct(GuestRange *, int);
void sub_000C4A80(void); void memory_glue_scratch48_array_destroy(void); int memory_writes_scratch48_array_destroy(GuestRange *, int);
void sub_001298F0(void); void memory_glue_hit_collector_destroy(void); int memory_writes_hit_collector_destroy(GuestRange *, int);
void sub_000BCE10(void); void memory_glue_collector_take_pair(void); int memory_writes_collector_take_pair(GuestRange *, int);
void sub_000BCFC0(void); void memory_glue_pair_collector_destroy(void); int memory_writes_pair_collector_destroy(GuestRange *, int);
void sub_0010D950(void); void memory_glue_vertex_data_release(void); int memory_writes_vertex_data_release(GuestRange *, int);
void sub_00186FE0(void); void memory_glue_named_object_destroy(void); int memory_writes_named_object_destroy(GuestRange *, int);
void sub_00181500(void); void memory_glue_manager_release(void); int memory_writes_manager_release(GuestRange *, int);
void sub_00181540(void); void memory_glue_manager_release_sized(void);
void sub_0004EC10(void); void memory_glue_vertex_base_delete(void); int memory_writes_vertex_base_delete(GuestRange *, int);
void sub_0004ED20(void); void memory_glue_vertex_object_destroy(void); int memory_writes_vertex_object_destroy(GuestRange *, int);
void sub_000666E0(void); void memory_glue_vertex_object_delete(void); int memory_writes_vertex_object_delete(GuestRange *, int);
void sub_000F2990(void); void memory_glue_block_pair_free(void); int memory_writes_block_pair_free(GuestRange *, int);
void sub_00095C60(void); void memory_glue_owned_blocks_erase(void); int memory_writes_owned_blocks_erase(GuestRange *, int);
void sub_000E6B90(void); void memory_glue_resource_parts_unload(void); int memory_writes_resource_parts_unload(GuestRange *, int);
void sub_000E6D90(void); void memory_glue_resource_unload(void); int memory_writes_resource_unload(GuestRange *, int);
void sub_0006FCB0(void); void memory_glue_class_22b894_delete(void); int memory_writes_vtable_only_delete(GuestRange *, int);
void sub_000D9A70(void); void memory_glue_class_23389c_delete(void); int memory_writes_class_23389c_delete(GuestRange *, int);
void sub_000DE820(void); void memory_glue_six_lists_delete(void); int memory_writes_six_lists_delete(GuestRange *, int);
void sub_00181580(void); void memory_glue_class_23d78c_delete(void);
void sub_00070D80(void); void memory_glue_class_22bb38_delete(void); int memory_writes_class_22bb38_delete(GuestRange *, int);
void sub_000D2860(void); void memory_glue_class_233428_delete(void); int memory_writes_class_233428_delete(GuestRange *, int);
void sub_001A2C80(void); void memory_glue_class_2400a4_delete(void);
void sub_00079D40(void); void memory_glue_dword_array_destroy(void); int memory_writes_array_destroy(GuestRange *, int);
void sub_000373A0(void); void memory_glue_owned_dword_array_destroy(void); int memory_writes_owned_dword_array_destroy(GuestRange *, int);
void sub_001A0000(void); void memory_glue_class_23ffa0_destroy(void); int memory_writes_class_23ffa0_destroy(GuestRange *, int);
void sub_0003A5B0(void); void memory_glue_class_228a70_destroy(void); int memory_writes_class_228a70_destroy(GuestRange *, int);
void sub_000CC390(void); void memory_glue_three_arrays_destroy(void); int memory_writes_three_arrays_destroy(GuestRange *, int);
void sub_000CC0D0(void); void memory_glue_three_arrays_construct(void); int memory_writes_three_arrays_construct(GuestRange *, int);
void sub_00095250(void); void memory_glue_dword3_array_destroy(void);
void sub_000BA420(void); void small_glue_body_saved_motion(void);
void sub_0012C610(void); void small_glue_wrapped_body_is_fixed(void);
void sub_001250C0(void); void small_glue_body_pair_push(void);
void sub_00124F40(void); void small_glue_body_pair_set_in_world(void);
void sub_00124AE0(void); void small_glue_body_pair_set_owner_and_layer(void);
void sub_00124910(void); void small_glue_body_pair_set_free(void);
void sub_00124930(void); void small_glue_body_pair_is_free(void);
void sub_001355F0(void); void small_glue_led_proxy_body_is_free(void);
void sub_0012AB50(void); void small_glue_body_set_collision_group(void); int small_writes_decline(GuestRange *, int);
void sub_0012AB10(void); void small_glue_body_set_layer(void);
void sub_00132530(void); void small_glue_body_create_with_own_shape(void);
void sub_000B9250(void); void small_glue_class_count_members(void);
void sub_000B9210(void); void small_glue_class_member_at(void);
void sub_001198C0(void); void small_glue_base_take_message(void);
void sub_0012C5F0(void); void small_glue_wrapped_body_is_keyframed(void);
void sub_000112F0(void); void abilities_glue_behaviour_value(void);
void sub_0010DFE0(void); void attach_glue_attachments_set_shown(void); int attach_writes_attachments_set_shown(GuestRange *, int);
void sub_00109710(void); void attach_glue_prop_set_shown(void); int attach_writes_prop_set_shown(GuestRange *, int);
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
void sub_00107C40(void); void sounds_glue_cue_play_from(void); int sounds_writes_cue_play_from(GuestRange *, int);
void sub_000D17F0(void); void sounds_glue_cue_pick(void); int sounds_writes_cue_pick(GuestRange *, int);
void sub_00097200(void); void sounds_glue_thought_lookup(void); int sounds_writes_thought_lookup(GuestRange *, int);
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
int health_writes_pool(GuestRange *, int);
int objects_writes_pool_entry(GuestRange *, int);
int objects_writes_entry_pool_add(GuestRange *, int);
int containers_writes_make_room(GuestRange *, int);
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
int containers_writes_slot_object_construct(GuestRange *, int);
int objects_writes_lua_unref(GuestRange *, int);
void vecmath_glue_angle_difference(void);
void vecmath_glue_fmod(void);
void vecmath_glue_quat_multiply(void);
void containers_glue_list_add_unique(void);
void containers_glue_list_remove(void);
void sub_00065F80(void); void containers_glue_listed_object_delete(void); int containers_writes_listed_object_delete(GuestRange *, int);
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
void sub_0001B6F0(void); void classes_glue_construct_226eac(void); int classes_writes_construct_226eac(GuestRange *, int);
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
void sub_00109820(void); void objects_glue_object_life_tick(void); int objects_writes_object_life_tick(GuestRange *, int);
void sub_0010BFB0(void); void objects_glue_attached_items_place(void); int objects_writes_attached_items_place(GuestRange *, int);
void sub_0010C320(void); void objects_glue_attached_lists_place(void); int objects_writes_attached_lists_place(GuestRange *, int);
void sub_000F86F0(void); void objects_glue_gui_script_number(void); int objects_writes_gui_script_number(GuestRange *, int);
void sub_000F87A0(void); void objects_glue_gui_script_vector(void); int objects_writes_gui_script_vector(GuestRange *, int);
void sub_0006DCB0(void); void objects_glue_holder_set_property(void); int objects_writes_holder_set_property(GuestRange *, int);
void sub_00111540(void); void objects_glue_variant_set_pick(void); int objects_writes_variant_set_pick(GuestRange *, int);
void sub_000D5410(void); void memstr_glue_format_into(void); int memstr_writes_format_into(GuestRange *, int);
void sub_000D5EF0(void); void vecmath_glue_quat_from_euler(void); int vecmath_writes_quat_from_euler(GuestRange *, int);
void sub_00111870(void); void vecmath_glue_facing_rotation(void); int vecmath_writes_facing_rotation(GuestRange *, int);
void sub_000D3D20(void); void vecmath_glue_sound_slot_in_range(void);
void sub_0009D620(void); void vecmath_glue_tilted_look_direction(void); int vecmath_writes_tilted_look_direction(GuestRange *, int);
void sub_00107D50(void); void animation_glue_kind_has_entry(void);
void sub_0010F680(void); void animation_glue_driven_track_set_position(void); int animation_writes_driven_track_set_position(GuestRange *, int);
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
void sub_000A70E0(void); void hash_glue_target_ref_copy(void); int hash_writes_target_ref_copy(GuestRange *, int);
void sub_000A7490(void); void hash_glue_target_holder_ref(void); int hash_writes_target_holder_ref(GuestRange *, int);
void sub_000A6F50(void); void hash_glue_target_ref_is_live(void);
int vecmath_writes_ecx_vec(GuestRange *, int);
int vecmath_writes_none(GuestRange *, int);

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
void handles_glue_handle_add_use(void);
int handles_writes_handle_add_use(GuestRange *, int);
void sub_000E5FF0(void); void handles_glue_handle_owner_set_handle(void); int handles_writes_handle_owner_set_handle(GuestRange *, int);
void sub_000E5F30(void); void handles_glue_shared_state_copy(void); int handles_writes_shared_state_copy(GuestRange *, int);
void sub_000E5B70(void); void handles_glue_state_record_copy_construct(void); int handles_writes_state_record_copy_construct(GuestRange *, int);
void sub_000E6430(void); void handles_glue_handle_release_use(void); int handles_writes_handle_release_use(GuestRange *, int);
void sub_000E60E0(void); void handles_glue_state_record_destroy(void); int handles_writes_state_record_destroy(GuestRange *, int);
void sub_000CE9A0(void); void handles_glue_held_entries_resolve(void); int handles_writes_decline(GuestRange *, int);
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
void classes_glue_construct_234308(void);
int classes_writes_ecx_e4(GuestRange *, int);
void sub_000F25F0(void);
void sub_000E0090(void); void classes_glue_drawn_state_make(void); int classes_writes_drawn_state_make(GuestRange *, int);
void sub_000E00B0(void); void classes_glue_parted_mesh_make(void); int classes_writes_parted_mesh_make(GuestRange *, int);
void sub_000F86E0(void); void classes_glue_class_2350a4_destroy(void); int classes_writes_decline(GuestRange *, int);
void classes_glue_construct_234e24(void);
void sub_000C3A10(void);
void leaves_glue_add_14(void);
int leaves_writes_ecx_14_4(GuestRange *, int);
void sub_000FBFF0(void);
void lists_glue_list_move_to_tail(void);
int lists_writes_list_move_to_tail(GuestRange *, int);

void sub_000F8160(void);
void sub_000F8250(void); void memory_glue_runs_unpack(void); int memory_writes_runs_unpack(GuestRange *, int);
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
void sub_00075470(void); void lists_glue_construct_thread_pool(void); int lists_writes_construct_thread_pool(GuestRange *, int);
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
void sub_000F8CF0(void);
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
void sub_0010BF40(void); void timing_glue_targets_bias(void); int timing_writes_targets_bias(GuestRange *, int);
void sub_0010EA10(void); void rng_glue_random_triple_set(void); int rng_writes_random_triple_set(GuestRange *, int);
void sub_0010C140(void); void timing_glue_targets_emit(void); int timing_writes_targets_emit(GuestRange *, int);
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
void sub_000FBF90(void);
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
void sub_000FEF00(void); void lists_glue_record_by_key(void);
void sub_0007E570(void); void abilities_glue_controller_query(void);
void sub_000E6020(void); void handles_glue_owner_set_ready_value(void); int handles_writes_owner_set_ready_value(GuestRange *, int);
void sub_000F0580(void); void handles_glue_owner_list_set_ready_value(void); int handles_writes_owner_list_set_ready_value(GuestRange *, int);
void sub_000F0660(void); void handles_glue_optional_owner_list_set_ready_value(void); int handles_writes_optional_owner_list_set_ready_value(GuestRange *, int);
void sub_000F0D10(void); void handles_glue_mesh_owners_ready(void); int handles_writes_mesh_owners_ready(GuestRange *, int);
void sub_000E6E20(void); void handles_glue_patch_owners_ready(void); int handles_writes_patch_owners_ready(GuestRange *, int);
void sub_000CE830(void); void containers_glue_probe_table_value(void);
void sub_000F9350(void); void containers_glue_pair_set_sync_direction(void); int containers_writes_pair_set_sync_direction(GuestRange *, int);
void sub_00061E10(void); void containers_glue_state_sync_pairs(void);
void sub_000E1660(void); void view_glue_project_point(void); int view_writes_project_point(GuestRange *, int);
void sub_0005FA40(void); void view_glue_segment_bar_step(void); int view_writes_segment_bar_step(GuestRange *, int);
void sub_00061D90(void); void view_glue_marker_put_over(void);
void sub_00063000(void); void view_glue_hud_present_reticle(void); int view_writes_nothing(GuestRange *, int);
void sub_0006F440(void); void view_glue_hud_condition_shows(void);
void sub_0001E820(void); void arrays_glue_value_key_table_lookup(void); int arrays_writes_value_key_table_lookup(GuestRange *, int);
void sub_00042BF0(void); void arrays_glue_entries_amount_total(void);
void sub_0008A5B0(void); void arrays_glue_keyed_entry12_find(void);
void sub_000FDE20(void); void lists_glue_queue_push_tracked(void); int lists_writes_queue_push_tracked(GuestRange *, int);
void sub_000FDAC0(void); void lists_glue_queue_deliver_all(void);
void sub_000FDEC0(void); void lists_glue_attached_object_change(void); int lists_writes_attached_object_change(GuestRange *, int);
void sub_0006B470(void); void lists_glue_record_list_create(void); int lists_writes_record_list_create(GuestRange *, int);
void sub_000F9F90(void); void lists_glue_callback_list_append(void); int lists_writes_callback_list_append(GuestRange *, int);
void sub_000FAE50(void); void lists_glue_keyed_record_get(void); int lists_writes_keyed_record_get(GuestRange *, int);
void sub_000EBAD0(void); void containers_glue_qword_array_erase(void); int containers_writes_qword_array_erase(GuestRange *, int);
void sub_0006E2F0(void); void small_glue_stored_compare(void);
void sub_000D6B40(void); void geometry_glue_placed_matrix_set(void); int geometry_writes_placed_matrix(GuestRange *, int);
void sub_000E7BD0(void); void geometry_glue_bounded_body_update(void); int geometry_writes_bounded_body_update(GuestRange *, int);
void sub_0011EFB0(void); void geometry_glue_item_place(void); int geometry_writes_item_place(GuestRange *, int);
void sub_000E79F0(void); void geometry_glue_placeable_start(void); int geometry_writes_placeable_start(GuestRange *, int);
void sub_000FBD60(void);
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
void sub_000FD7A0(void);
void lists_glue_list_drop_last(void);
int lists_writes_list_drop_last(GuestRange *, int);
void sub_000FF3C0(void);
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
void arrays_glue_bsearch_u32(void);
void sub_00097C00(void);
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
void sub_000E7810(void);
void sub_000E7830(void); void classes_glue_destroy_23417c(void); int classes_writes_destroy_23417c(GuestRange *, int);
void sub_000E50D0(void); void classes_glue_delete_23417c(void); int classes_writes_delete_23417c(GuestRange *, int);
void sub_000E97A0(void); void classes_glue_destroy_234cbc(void); int classes_writes_destroy_234cbc(GuestRange *, int);
void classes_glue_construct_23417c(void);
void sub_000FF110(void);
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
void sub_00064020(void); void contact_glue_view_sweep_follow_camera(void); int contact_writes_view_sweep_follow_camera(GuestRange *, int);
void sub_00063A70(void); void contact_glue_view_sweep_choose_kinds(void); int contact_writes_view_sweep_choose_kinds(GuestRange *, int);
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
void sub_000C2730(void); void contact_glue_motion_set_mass(void); int contact_writes_motion_set_mass(GuestRange *, int);
void sub_001329E0(void); void contact_glue_entity_body_release(void);
void sub_000C0290(void); void contact_glue_phantom_tell_entered(void);
void sub_000C02F0(void); void contact_glue_phantom_tell_left(void);
void sub_000C04C0(void); void contact_glue_box_phantom_object_left(void);
void sub_000C0530(void); void contact_glue_box_phantom_object_entered(void);
void sub_000C5890(void); void contact_glue_world_tell_body_added(void);
void sub_000C5F10(void); void contact_glue_world_tell_step_done(void);
void sub_000C5FB0(void); void contact_glue_world_tell_collision_done(void);
void sub_000C5C50(void); void contact_glue_world_tell_contact(void);
void sub_000C3920(void); void contact_glue_body_tell_contact(void);
void sub_00123EE0(void); void contact_glue_swept_mover_fit_phantom(void);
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

void sub_00165B50(void); void matrix_glue_triangle_support_point(void); int matrix_writes_triangle_support_point(GuestRange *, int);

void sub_000C1190(void); void matrix_glue_placement_cache_first(void); int matrix_writes_placement_cache_first(GuestRange *, int);

void sub_000C1260(void); void matrix_glue_placement_cache_second(void); int matrix_writes_placement_cache_second(GuestRange *, int);
void sub_001009A0(void); void small_glue_successor(void); int small_writes_none(GuestRange *, int);
void sub_0011EFA0(void); void small_glue_embedded_block_address(void); int small_writes_none(GuestRange *, int);
void sub_00018A70(void); void arrays_glue_first_slot_flagged(void); int leaves_writes_none(GuestRange *, int);
void sub_0012C630(void); void objects_glue_source_flag_set(void); int objects_writes_none(GuestRange *, int);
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
void sub_000E7C90(void); void arrays_glue_indexed_entries_allocate(void); int arrays_writes_indexed_entries_allocate(GuestRange *, int);
void sub_00123CC0(void); void classes_glue_object_123cc0_init(void); int classes_writes_object_123cc0_init(GuestRange *, int);
void sub_0012A9E0(void); void small_glue_target_field_0c(void); int small_writes_none(GuestRange *, int);
void sub_00038750(void); void arrays_glue_dword_array_clear(void); int arrays_writes_dword_array_clear(GuestRange *, int);
void sub_001210B0(void); void classes_glue_init_1210b0(void); int classes_writes_init_1210b0(GuestRange *, int);
void sub_000BA020(void); void small_glue_word_0a_signed(void); int small_writes_none(GuestRange *, int);
void sub_000BA010(void); void small_glue_word_0a_unsigned(void); int small_writes_none(GuestRange *, int);
void sub_0011BA70(void); void small_glue_target_field_04(void); int small_writes_none(GuestRange *, int);
void sub_000E0110(void); void classes_glue_record_0110_init(void); int classes_writes_record_0110_init(GuestRange *, int);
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
void sub_000F8040(void); void geometry_glue_spheres_touching_region(void); int geometry_writes_spheres_touching_region(GuestRange *, int);
void sub_00062E30(void); void lists_glue_follow_focus(void); int lists_writes_follow_focus(GuestRange *, int);
void sub_000D2350(void); void sounds_glue_volume_millibels(void); int sounds_writes_volume_millibels(GuestRange *, int);
void sub_000D2D50(void); void sounds_glue_streamed_sound_goes_on(void); int sounds_writes_decline(GuestRange *, int);
void sub_00164070(void); void classes_glue_construct_child_of_parent(void); int classes_writes_construct_child_of_parent(GuestRange *, int);
void sub_001345F0(void); void containers_glue_inline_array56_clear(void); int containers_writes_inline_array56_clear(GuestRange *, int);
void sub_000C22F0(void); void classes_glue_base_vtable_set(void); int classes_writes_base_vtable_set(GuestRange *, int);
void sub_0008B120(void); void containers_glue_sorted_key_value_insert(void); int containers_writes_sorted_value_key_insert(GuestRange *, int);
void sub_0008B230(void); void containers_glue_sorted_pair_insert_unless_empty(void); int containers_writes_sorted_pair_insert_unless_empty(GuestRange *, int);
void sub_0008B260(void); void containers_glue_sorted_record12_upsert(void); int containers_writes_sorted_record12_upsert(GuestRange *, int);
void sub_000980E0(void); void containers_glue_tagged_message_dispatch(void); int containers_writes_tagged_message_dispatch(GuestRange *, int);
void sub_00092EC0(void); void geometry_glue_camera_array_update(void); int geometry_writes_camera_array_update(GuestRange *, int);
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
void sub_0001AFD0(void); void classes_glue_construct_226e60(void); int classes_writes_construct_226e60(GuestRange *, int);
void sub_000CFB60(void); void objects_glue_destroy_232a14(void); int objects_writes_destroy_232a14(GuestRange *, int);
void sub_0008AD10(void); void containers_glue_sorted_pair_table_find(void); int containers_writes_sorted_pair_table_find(GuestRange *, int);
void sub_00094D00(void); void containers_glue_inline_array24_clear(void); int containers_writes_inline_array24_clear(GuestRange *, int);
void sub_0001AF40(void); void containers_glue_destroy_226e60(void); int containers_writes_destroy_226e60(GuestRange *, int);
void sub_000299B0(void); void containers_glue_destroy_22803c(void);
void sub_0001C630(void); void containers_glue_state_delete(void); int containers_writes_state_delete(GuestRange *, int);
void sub_0001C260(void); void containers_glue_state_with_part_delete(void); int containers_writes_state_with_part_delete(GuestRange *, int);
void sub_00029480(void); void containers_glue_state_227fe8_delete(void);
void sub_00139470(void); void objects_glue_lua_is_userdata(void); int objects_writes_none(GuestRange *, int);
void sub_001393F0(void); void objects_glue_lua_is_function(void); int objects_writes_none(GuestRange *, int);
void sub_000D7430(void); void geometry_glue_oriented_box_set(void); int geometry_writes_oriented_box_set(GuestRange *, int);
void sub_000D6DA0(void); void geometry_glue_oriented_box_transform(void);
void sub_0005F840(void); void geometry_glue_box_screen_place(void); int geometry_writes_box_screen_place(GuestRange *, int);
void sub_0001EDB0(void); void containers_glue_sorted_value_key_insert(void); int containers_writes_sorted_value_key_insert(GuestRange *, int);
void sub_000AADB0(void); void lod_glue_measure_squared(void); int lod_writes_measure_squared(GuestRange *, int);
void sub_000AB360(void); void lod_glue_placed_wanted(void); int lod_writes_placed_wanted(GuestRange *, int);
void sub_000AB240(void); void lod_glue_placed_put_away(void);
void sub_00032B90(void); void classes_glue_timed_state_advance(void); int classes_writes_timed_state_advance(GuestRange *, int);
void sub_00035380(void); void classes_glue_steering_take_stock(void);
void sub_000329F0(void); void classes_glue_timed_state_update(void); int classes_writes_decline(GuestRange *, int);
void sub_001363C0(void); void classes_glue_construct_2380c0(void); int classes_writes_construct_2380c0(GuestRange *, int);
void sub_00094B20(void); void containers_glue_inline_array24_insert(void); int containers_writes_inline_array24_insert(GuestRange *, int);
void sub_00136E70(void); void containers_glue_compound_add_part(void); int containers_writes_compound_add_part(GuestRange *, int);
void sub_00094D40(void); void containers_glue_inline_array24_set_named(void); int containers_writes_inline_array24_set_named(GuestRange *, int);
void sub_00094BA0(void); void containers_glue_inline_array24_set_only(void); int containers_writes_inline_array24_set_only(GuestRange *, int);
void sub_000D6490(void); void matrix_glue_multiply_in_place(void); int matrix_writes_mat4_this(GuestRange *, int);
void sub_00107E80(void); void objects_glue_helper_value(void); int objects_writes_helper_value(GuestRange *, int);
void sub_0007D600(void); void containers_glue_inline_array56_insert(void); int containers_writes_inline_array56_insert(GuestRange *, int);
void sub_00134620(void); void containers_glue_inline_array56_append(void); int containers_writes_inline_array56_append(GuestRange *, int);
void sub_000AA590(void); void vertex_glue_format_take_over(void); int vertex_writes_format_take_over(GuestRange *, int);
void sub_000AA7B0(void); void vertex_glue_drawable_step(void); int vertex_writes_drawable_step(GuestRange *, int);
void sub_000AA610(void); void vertex_glue_construct_22ae78(void); int vertex_writes_construct_22ae78(GuestRange *, int);
void sub_000A9D80(void); void vertex_glue_object_22ae78_set_fixed(void); int vertex_writes_object_22ae78_set_fixed(GuestRange *, int);
void sub_000E2850(void); void objects_glue_part_of_kind(void); int objects_writes_none(GuestRange *, int);
void sub_0011D100(void); void lists_glue_chain_release_to_pool(void); int lists_writes_chain_release_to_pool(GuestRange *, int);
void sub_000D6BC0(void); void geometry_glue_oriented_box_corners(void); int geometry_writes_oriented_box_corners(GuestRange *, int);
void sub_00108670(void); void geometry_glue_model_second_box_bounds(void); int geometry_writes_model_box_bounds(GuestRange *, int);
void sub_001087A0(void); void geometry_glue_model_first_box_bounds(void);
void sub_000BB700(void); void small_glue_field_0xc0(void); int small_writes_none(GuestRange *, int);
void sub_000D0A90(void); void objects_glue_object_manager(void); int objects_writes_none(GuestRange *, int);
void sub_000E19B0(void); void small_glue_zero_1arg(void); int small_writes_none(GuestRange *, int);
void sub_000C6FD0(void); void classes_glue_init_c36d0_returning_self(void); int leaves_writes_ecx_18(GuestRange *, int);
void sub_00185290(void); void classes_glue_init_with_transform(void); int classes_writes_init_with_transform(GuestRange *, int);
void sub_000E4F90(void); void classes_glue_named_record_construct(void); int classes_writes_named_record_construct(GuestRange *, int);
void sub_000F58D0(void); void classes_glue_angle_parameters_construct(void); int classes_writes_angle_parameters_construct(GuestRange *, int);
void sub_000E5010(void); void classes_glue_ten_value_parameters_construct(void); int classes_writes_ten_value_parameters_construct(GuestRange *, int);
void sub_0008ADC0(void); void arrays_glue_keyed_entry12_lookup_second(void); int arrays_writes_keyed_entry12_lookup(GuestRange *, int);
void sub_0007B180(void); void arrays_glue_named_pair_lookup(void); int arrays_writes_named_pair_lookup(GuestRange *, int);
void sub_000F8DE0(void); void containers_glue_inline_dword_array_append(void); int containers_writes_inline_dword_array_append(GuestRange *, int);
void sub_0001AAD0(void); void arrays_glue_random_pick_for_key(void); int arrays_writes_random_pick_for_key(GuestRange *, int);
void sub_000CB260(void); void objects_glue_take_value_from_source(void); int objects_writes_take_value_from_source(GuestRange *, int);
void sub_000BA090(void); void matrix_glue_oriented_object_construct(void); int matrix_writes_oriented_object_construct(GuestRange *, int);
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
void sub_000923C0(void); void containers_glue_element12_make_room(void); int containers_writes_element12_make_room(GuestRange *, int);
void sub_000E01D0(void); void small_glue_true_2args(void); int small_writes_none(GuestRange *, int);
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
void sub_0010DCC0(void); void vertex_glue_format_set_one(void); int vertex_writes_format_set_one(GuestRange *, int);
void sub_000E6340(void); void handles_glue_handle_object_span(void); int handles_writes_handle_object_span(GuestRange *, int);
void sub_000C83B0(void); void matrix_glue_solid_properties_block_reset(void); int matrix_writes_solid_properties_block_reset(GuestRange *, int);
void sub_001139E0(void); void hash_glue_counted_table_erase(void); int hash_writes_counted_table_erase(GuestRange *, int);
void sub_0011CC90(void); void hash_glue_table_key_pair_erase(void); int hash_writes_table_key_pair_erase(GuestRange *, int);
void sub_000E2680(void); void lists_glue_link_tree_fix(void); int lists_writes_link_tree_fix(GuestRange *, int);
void sub_00021E10(void); void objects_glue_node_group_set_flag20(void); int objects_writes_node_group_set_flag20(GuestRange *, int);
void sub_00115D00(void); void hash_glue_value_full_probe(void); int hash_writes_none(GuestRange *, int);
void sub_000810F0(void); void arrays_glue_sorted_map_find(void); int arrays_writes_sorted_map_find(GuestRange *, int);
void sub_000F9300(void); void containers_glue_pair_set_add_subtree(void); int containers_writes_pair_set_add_subtree(GuestRange *, int);
void sub_0012AD10(void); void containers_glue_node_first_attribute(void); int small_writes_none(GuestRange *, int);
void sub_00129A90(void); void containers_glue_node_id_remove(void); int containers_writes_node_id_remove(GuestRange *, int);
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
void sub_001A6380(void); void matrix_glue_world_box_of_extent_and_point(void); int matrix_writes_world_box_of_extent_and_point(GuestRange *, int);
void sub_001A00C0(void); void view_glue_command_append_c9fcfe2a(void); int view_writes_command_append(GuestRange *, int);
void sub_000E9920(void); void camera_glue_view_setup(void); int camera_writes_view_setup(GuestRange *, int);
void sub_000F5790(void); void camera_glue_lens_aim_node(void); int camera_writes_lens_aim_node(GuestRange *, int);
void sub_001133E0(void); void camera_glue_effects_apply(void); int camera_writes_decline(GuestRange *, int);
void sub_001138E0(void); void camera_glue_effect_add(void); int camera_writes_effect_add(GuestRange *, int);
void sub_00113750(void); void camera_glue_manager_message(void);
void sub_0004C920(void); void camera_follow_glue_state_step(void); int camera_follow_writes_decline(GuestRange *, int);
void sub_0009F490(void); void camera_follow_glue_noted_states_step(void);
void sub_0009F450(void); void camera_follow_glue_noted_states_message(void);
void sub_0004CBE0(void); void camera_follow_glue_state_ask(void); int camera_follow_writes_state_ask(GuestRange *, int);
void sub_00080880(void); void camera_follow_glue_player_focus(void);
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
void sub_000F32E0(void); void lod_glue_level_meshes_update_bounds(void); int lod_writes_level_meshes_update_bounds(GuestRange *, int);
void sub_000E23A0(void); void lod_glue_drawn_node_destroy(void);
void sub_000E1A90(void); void lod_glue_nodes_delete(void);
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
void sub_000EF100(void); void draw_glue_mesh_shadow_draw(void); int draw_writes_mesh_shadow_draw(GuestRange *, int);
void sub_000EDE70(void); void draw_glue_skinned_shadow_draw(void); int draw_writes_skinned_shadow_draw(GuestRange *, int);
void sub_000EE2F0(void); void draw_glue_skin_draw(void); int draw_writes_skin_draw(GuestRange *, int);
void sub_000EE790(void); void draw_glue_skin_draw_depth(void); int draw_writes_skin_draw_depth(GuestRange *, int);
void sub_000E1900(void); void draw_glue_pose_matrices_allocate(void);
void sub_000F75B0(void); void draw_glue_bone_parts_shadow_draw(void);
void sub_000F72A0(void); void draw_glue_bone_parts_prepare(void);
void sub_000E7150(void); void draw_glue_sky_draw(void); int draw_writes_sky_draw(GuestRange *, int);
void sub_000F1B00(void); void draw_glue_particles_draw(void); int draw_writes_particles_draw(GuestRange *, int);
void sub_000E7970(void); void draw_glue_model_draw_through_other(void);
void sub_000E0C00(void); void draw_glue_picture_finished(void);
void sub_000E9650(void); void draw_glue_picture_draw(void);
void sub_000E86F0(void); void draw_glue_plants_draw(void); int draw_writes_plants_draw(GuestRange *, int);
void sub_000ECA70(void); void draw_glue_ground_draw(void); int draw_writes_ground_draw(GuestRange *, int);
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
void sub_00076DB0(void); void small_glue_sub_object_70_address(void);
void sub_000FD1D0(void); void hash_glue_table_owner_b0_get_value(void);
void sub_000D7040(void); void geometry_glue_sphere_touches_oriented_box(void);
void sub_0004F540(void); void small_glue_always_false(void);
void sub_000508A0(void); void small_glue_byte_c4(void);
void sub_000508F0(void); void small_glue_linked_flag_bit9_when_run_out(void);
void sub_00029A00(void); void small_glue_field_0x04_word(void);
void sub_000122C0(void); void small_glue_owner_of_sub_bc(void);
void sub_0011AB50(void); void objects_glue_object_group_place(void); int objects_writes_object_group_place(GuestRange *, int);
void sub_000F4700(void); void geometry_glue_spread_diagonals(void); int geometry_writes_spread_diagonals(GuestRange *, int);
void sub_000F4880(void); void geometry_glue_ripple_height(void); int geometry_writes_ripple_height(GuestRange *, int);
void sub_000F4380(void); void geometry_glue_ripple_update(void); int geometry_writes_ripple_update(GuestRange *, int);
void sub_000AD970(void); void geometry_glue_stalk_push_from(void); int geometry_writes_stalk_push_from(GuestRange *, int);
void sub_000ADEF0(void); void geometry_glue_stalks_push_from(void); int geometry_writes_stalks_push_from(GuestRange *, int);
void sub_000ABA40(void); void geometry_glue_insect_update(void); int geometry_writes_insect_update(GuestRange *, int);
void sub_000ADA70(void); void geometry_glue_stalk_step(void); int geometry_writes_stalk_step(GuestRange *, int);
void sub_0010BCB0(void); void containers_glue_search_table_find(void);
void sub_000740F0(void); void containers_glue_state_range_find(void);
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
void sub_000FFA70(void); void records_glue_record_mark_unlisted_slots(void); int records_writes_record_mark_unlisted_slots(GuestRange *, int);
void sub_0008A7D0(void); void containers_glue_sorted_key_lower_bound(void); int containers_writes_sorted_key_lower_bound(GuestRange *, int);
void sub_00115D50(void); void hash_glue_record_acquire_a(void); int hash_writes_record_acquire_a(GuestRange *, int);
void sub_00115DB0(void); void hash_glue_record_acquire_b(void); int hash_writes_record_acquire_b(GuestRange *, int);
void sub_00063E60(void); void hash_glue_keyed_object_is_gone(void); int hash_writes_keyed_object_is_gone(GuestRange *, int);
void sub_00074000(void); void hash_glue_live_object_by_key(void);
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
void sub_000C7BE0(void); void classes_glue_construct_23291c(void); int classes_writes_construct_23291c(GuestRange *, int);
void sub_00102FE0(void); void objects_glue_interval_squeeze(void); int objects_writes_interval_squeeze(GuestRange *, int);
void sub_000E4D50(void); void matrix_glue_object_set_z_axis(void); int matrix_writes_object_set_z_axis(GuestRange *, int);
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
void sub_000660E0(void); void containers_glue_bucket_find(void); int containers_writes_bucket_find(GuestRange *, int);
void sub_0002EAA0(void); void containers_glue_bucket_find24(void);
void sub_00069170(void); void containers_glue_name_flags_apply(void); int containers_writes_name_flags(GuestRange *, int);
void sub_001083B0(void); void objects_glue_scale_record_tick(void); int objects_writes_scale_record_tick(GuestRange *, int);
void sub_0009F6C0(void); void objects_glue_state_shown(void);
void sub_0006B280(void); void objects_glue_switched_object_set(void);
void sub_0006AF20(void); void objects_glue_places_message(void);
void sub_000685A0(void); void objects_glue_near_paths_update(void);
void sub_000884D0(void); void objects_glue_turn_taking_step(void);
void sub_000115F0(void); void objects_glue_owner_animator_tick(void); int objects_writes_owner_animator_tick(GuestRange *, int);
void sub_00019410(void); void objects_glue_carried_model_step(void); int objects_writes_carried_model_step(GuestRange *, int);
void sub_0004B5B0(void); void objects_glue_effect_model_step(void); int objects_writes_effect_model_step(GuestRange *, int);
void sub_00108EA0(void); void objects_glue_register_child_object(void); int objects_writes_register_child_object(GuestRange *, int);
void sub_0001AA10(void); void objects_glue_clip_sequence_start_step(void);
void sub_0001A880(void); void objects_glue_clip_sequence_message(void);
void sub_00018AC0(void); void objects_glue_sequence_host_hear(void);
void sub_00018A40(void); void objects_glue_character_play_sequence(void);

static const ReadableRoutine k_routines[] = {
    /* easy batch (issue: easy 13) */
    { 0x000C7330u, "addr_270cd4", sub_000C7330, small_glue_addr_270cd4, RET_INT, small_writes_none },
    { 0x000C6EA0u, "addr_270be4", sub_000C6EA0, small_glue_addr_270be4, RET_INT, small_writes_none },
    { 0x000B8410u, "addr_2709ec", sub_000B8410, small_glue_addr_2709ec, RET_INT, small_writes_none },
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
    { 0x000DEDA0u, "named_pool_index_of", sub_000DEDA0, lists_glue_named_pool_index_of, RET_INT, small_writes_none },
    { 0x00035010u, "angle_owner_set_wrapped", sub_00035010, geometry_glue_angle_owner_set_wrapped, RET_INT, geometry_writes_angle_owner_set_wrapped },
    { 0x00135A10u, "has_tracker_position", sub_00135A10, objects_glue_has_tracker_position, RET_INT, objects_writes_arg0_vec3_position },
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
    { 0x0001B6F0u, "construct_226eac", sub_0001B6F0, classes_glue_construct_226eac, RET_INT, classes_writes_construct_226eac },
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
    { 0x0001E3A0u, "dword_pair_set", sub_0001E3A0, small_glue_dword_pair_set, RET_INT, small_writes_dword_pair },
    { 0x001046E0u, "handle_top_flag_set", sub_001046E0, small_glue_handle_top_flag_set, RET_INT, small_writes_handle_ac_4 },
    { 0x000E2800u, "owner_release_links", sub_000E2800, lists_glue_owner_release_links, RET_INT, lists_writes_owner_release_links },
    { 0x000E5220u, "set_release_links_of_kind", sub_000E5220, lists_glue_set_release_links_of_kind, RET_INT, lists_writes_set_release_links_of_kind },
    { 0x000FD630u, "list_44_find_2c_alias", sub_000FD630, lists_glue_list_44_find_2c_alias, RET_INT, leaves_writes_none },
    { 0x00089A10u, "global_265a48", sub_00089A10, small_glue_global_265a48, RET_INT, small_writes_none },
    { 0x000B7950u, "bounds_object_init", sub_000B7950, geometry_glue_bounds_object_init, RET_INT, geometry_writes_bounds_object_init },
    { 0x000C3430u, "pair_holder_take", sub_000C3430, containers_glue_pair_holder_take, RET_INT, containers_writes_pair_holder_take },
    { 0x00136330u, "packed_code", sub_00136330, containers_glue_packed_code, RET_INT, small_writes_none },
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
    { 0x0011A390u, "chain_release_all", sub_0011A390, lists_glue_chain_release_all, RET_INT, lists_writes_chain_release_all },
    { 0x000D4260u, "rng_set_seed",       sub_000D4260, rng_glue_set_seed,       RET_VOID, rng_writes },
    { 0x000D4290u, "rng_below",          sub_000D4290, rng_glue_below,          RET_INT,  rng_writes },
    { 0x000D42C0u, "rng_unit",           sub_000D42C0, rng_glue_unit,           RET_ST0,  rng_writes },
    { 0x000F29B0u, "link_pool_release_chain", sub_000F29B0, lists_glue_link_pool_release_chain, RET_INT, lists_writes_link_pool_release_chain },
    { 0x000F2CE0u, "cell_map_place", sub_000F2CE0, lists_glue_cell_map_place, RET_VOID, lists_writes_cell_map_place },
    { 0x000E2AB0u, "node_cells_place", sub_000E2AB0, lists_glue_node_cells_place, RET_VOID, lists_writes_node_cells_place },
    { 0x0017F670u, "fft_split_pass", sub_0017F670, fft_glue_split_pass, RET_VOID, fft_writes_split_pass },
    { 0x000AB910u, "random_offset_point", sub_000AB910, rng_glue_random_offset_point, RET_INT, rng_writes_offset_point },
    { 0x000D4300u, "rng_in_range_float", sub_000D4300, rng_glue_in_range_float, RET_ST0,  rng_writes },
    { 0x000D4350u, "rng_in_range_int",   sub_000D4350, rng_glue_in_range_int,   RET_INT,  rng_writes },
    { 0x0010E290u, "hash_find",          sub_0010E290, hash_find_glue,          RET_INT,  hash_find_writes },
    { 0x000E3430u, "resource_object_share", sub_000E3430, resources_glue_object_share, RET_INT, resources_writes_object_share },
    { 0x000E3540u, "resource_object_make", sub_000E3540, resources_glue_object_make, RET_INT, resources_writes_decline },
    { 0x000E3650u, "shared_object_copy", sub_000E3650, resources_glue_shared_object_copy, RET_INT, resources_writes_shared_object_copy },
    { 0x000E3320u, "object_state_copy", sub_000E3320, resources_glue_object_state_copy, RET_INT, resources_writes_decline },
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
    { 0x0010E3F0u, "hash_get_value", sub_0010E3F0, hash_get_value_glue, RET_INT, hash_writes_none },
    { 0x00109F70u, "global_table_get_value", sub_00109F70, global_table_get_value_glue, RET_INT, hash_writes_none },
    { 0x00110230u, "table_owner_get_value", sub_00110230, table_owner_glue_get_value, RET_INT, table_owner_writes_get_value },
    { 0x000DC6B0u, "resource_find", sub_000DC6B0, resources_glue_find, RET_INT, resources_writes_arg_slots },
    { 0x000DB500u, "resource_manager_find", sub_000DB500, resources_glue_manager_find, RET_INT, resources_writes_arg_slots },
    { 0x000DB1E0u, "resource_manager_find_first", sub_000DB1E0, resources_glue_manager_find_first, RET_INT, resources_writes_arg_slots },
    { 0x0010F010u, "damage_multiplier", sub_0010F010, resources_glue_damage_multiplier, RET_ST0, small_writes_none },
    { 0x000D81B0u, "context_take", sub_000D81B0, globals_glue_context_take, RET_INT, globals_writes_context_range },
    { 0x000DBA60u, "context_take_pages", sub_000DBA60, globals_glue_context_take_pages, RET_INT, globals_writes_context_take_pages },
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
    { 0x000CC780u, "clip_start", sub_000CC780, animation_glue_clip_start, RET_VOID, animation_writes_clip_start },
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
    { 0x0001E6D0u, "best_slot_forget_offered", sub_0001E6D0, damage_glue_best_slot_forget_offered, RET_VOID, damage_writes_best_slot_forget_offered },
    { 0x001226A0u, "movie_is_playing", sub_001226A0, movie_glue_is_playing, RET_INT, movie_writes_none },
    { 0x00122760u, "movie_draw", sub_00122760, movie_glue_draw, RET_VOID, movie_writes_decline },
    { 0x00122910u, "lua_movie_is_playing", sub_00122910, movie_glue_lua_is_playing, RET_INT, movie_writes_lua_push },
    { 0x00122780u, "movie_full_screen", sub_00122780, movie_glue_full_screen, RET_AL, movie_writes_decline },
    { 0x00122AB0u, "lua_movie_full_screen", sub_00122AB0, movie_glue_lua_full_screen, RET_INT, movie_writes_decline },
    { 0x00122850u, "movie_stop", sub_00122850, movie_glue_stop, RET_VOID, movie_writes_decline },
    { 0x00122B00u, "lua_movie_stop", sub_00122B00, movie_glue_lua_stop, RET_INT, movie_writes_decline },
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
    { 0x00058750u, "hold_body_is_supported", sub_00058750, movement_glue_hold_body_is_supported, RET_AL, movement_writes_hold_body_is_supported },
    { 0x00058730u, "hold_body_before_step", sub_00058730, movement_glue_hold_body_before_step, RET_VOID, movement_owner_writes_decline },
    { 0x00058B80u, "hold_states_step", sub_00058B80, movement_glue_hold_states_step, RET_VOID, movement_owner_writes_decline },
    { 0x0004EE40u, "companion_follow", sub_0004EE40, movement_glue_companion_follow, RET_VOID, movement_owner_writes_decline },
    { 0x0008E4E0u, "hover_engine_sound", sub_0008E4E0, movement_glue_hover_engine_sound, RET_VOID, movement_owner_writes_decline },
    { 0x00082250u, "mover_velocity", sub_00082250, movement_glue_mover_velocity, RET_VOID, movement_writes_mover_velocity },
    { 0x00082270u, "mover_set_velocity", sub_00082270, movement_glue_mover_set_velocity, RET_VOID, movement_owner_writes_decline },
    { 0x00012130u, "body_owner_velocity", sub_00012130, movement_glue_body_owner_velocity, RET_VOID, movement_writes_body_owner_velocity },
    { 0x0008E320u, "mover_measure_ground_speed", sub_0008E320, movement_glue_mover_measure_ground_speed, RET_VOID, movement_writes_mover_measure_ground_speed },
    { 0x001095C0u, "attach_follow_node", sub_001095C0, attach_glue_follow_node, RET_VOID, attach_writes_follow_node },
    { 0x000A2B70u, "attach_follow_plainly", sub_000A2B70, attach_glue_follow_plainly, RET_VOID, attach_writes_follow_node },
    { 0x00086150u, "attach_follow_with_body", sub_00086150, attach_glue_follow_with_body, RET_VOID, attach_writes_decline },
    { 0x00094180u, "emitter_update", sub_00094180, emitters_glue_update_one, RET_VOID, emitters_writes_update_one },
    { 0x00094A90u, "emitters_update", sub_00094A90, emitters_glue_update, RET_VOID, emitters_writes_update },
    { 0x00094170u, "emitter_arm", sub_00094170, emitters_glue_arm_one, RET_VOID, emitters_writes_arm_one },
    { 0x00094AE0u, "emitters_arm", sub_00094AE0, emitters_glue_arm, RET_VOID, emitters_writes_arm },
    { 0x00121AE0u, "particles_start_at_point", sub_00121AE0, emitters_glue_particles_start_at_point, RET_VOID, emitters_writes_particles_start },
    { 0x00121860u, "particles_start_on_ring", sub_00121860, emitters_glue_particles_start_on_ring, RET_VOID, emitters_writes_particles_start },
    { 0x0011F100u, "particle_stream_count", sub_0011F100, emitters_glue_particle_stream_count, RET_INT, emitters_writes_particle_stream_count },
    { 0x0011FA30u, "quad_particles_step", sub_0011FA30, emitters_glue_quad_particles_step, RET_VOID, emitters_writes_quad_particles_step },
    { 0x0011E8E0u, "solid_particles_step", sub_0011E8E0, emitters_glue_solid_particles_step, RET_VOID, emitters_writes_solid_particles_step },
    { 0x0011F5E0u, "quad_particles_make", sub_0011F5E0, emitters_glue_quad_particles_make, RET_VOID, emitters_writes_quad_particles_make },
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
    { 0x00057D50u, "twist_bones", sub_00057D50, movement_glue_twist_bones, RET_VOID, movement_writes_twist_bones },
    { 0x00051680u, "movement_owner_message", sub_00051680, movement_glue_owner_message, RET_VOID, movement_message_writes_decline },
    { 0x0004F6B0u, "state_request", sub_0004F6B0, powers_glue_state_request, RET_INT, powers_writes_state_request },
    { 0x000991A0u, "state_tick", sub_000991A0, powers_glue_state_tick, RET_VOID, powers_writes_decline },
    { 0x00097C90u, "begin_target", sub_00097C90, powers_glue_begin_target, RET_AL, powers_writes_decline },
    { 0x00098050u, "end_target", sub_00098050, powers_glue_end_target, RET_VOID, powers_writes_decline },
    { 0x000A0480u, "lock_recently_active", sub_000A0480, powers_glue_lock_recently_active, RET_AL, powers_writes_lock_recently_active },
    { 0x00082310u, "mover_wanted_heading", sub_00082310, powers_glue_mover_wanted_heading, RET_ST0, powers_writes_mover_wanted_heading },
    { 0x0009D230u, "charged_ability_message", sub_0009D230, powers_glue_charged_ability_message, RET_VOID, powers_writes_decline },
    { 0x00097D70u, "drop_lock", sub_00097D70, powers_glue_drop_lock, RET_VOID, powers_writes_decline },
    { 0x0009A6C0u, "lock_try_begin", sub_0009A6C0, powers_glue_lock_try_begin, RET_AL, powers_writes_decline },
    { 0x0009A760u, "lock_end", sub_0009A760, powers_glue_lock_end, RET_VOID, powers_writes_decline },
    { 0x0009A420u, "lock_any_ability_has_target", sub_0009A420, powers_glue_lock_any_ability_has_target, RET_AL, powers_writes_lock_any_ability_has_target },
    { 0x000A19F0u, "scan_goto", sub_000A19F0, powers_glue_scan_goto, RET_VOID, powers_writes_decline },
    { 0x00099120u, "scan_counter", sub_00099120, powers_glue_scan_counter, RET_VOID, powers_writes_decline },
    { 0x00098FA0u, "scan_finish", sub_00098FA0, powers_glue_scan_finish, RET_VOID, powers_writes_decline },
    { 0x000A1A30u, "scan_end", sub_000A1A30, powers_glue_scan_end, RET_VOID, powers_writes_decline },
    { 0x000A3C90u, "scan_try_begin", sub_000A3C90, powers_glue_scan_try_begin, RET_AL, powers_writes_decline },
    { 0x000A1320u, "scan_target_handle", sub_000A1320, powers_glue_scan_target_handle, RET_INT, powers_writes_scan_target_handle },
    { 0x000A3750u, "creature_ability_target", sub_000A3750, powers_glue_creature_ability_target, RET_INT, powers_writes_ability_target_found },
    { 0x000A5800u, "pk_ability_target", sub_000A5800, powers_glue_pk_ability_target, RET_INT, powers_writes_ability_target_found },
    { 0x0010E9E0u, "pool_from_range", sub_0010E9E0, health_glue_pool_from_range, RET_INT, health_writes_pool_from_range },
    { 0x00085750u, "health_state_until_spent", sub_00085750, health_glue_state_until_spent, RET_VOID, health_writes_decline },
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
    { 0x00107C40u, "cue_play_from", sub_00107C40, sounds_glue_cue_play_from, RET_INT, sounds_writes_cue_play_from },
    { 0x000D17F0u, "cue_pick", sub_000D17F0, sounds_glue_cue_pick, RET_INT, sounds_writes_cue_pick },
    { 0x00097200u, "thought_lookup", sub_00097200, sounds_glue_thought_lookup, RET_AL, sounds_writes_thought_lookup },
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
    { 0x000D8160u, "context_pop", sub_000D8160, objects_glue_context_pop, RET_INT, objects_writes_context },
    { 0x00089840u, "global_249ae4", sub_00089840, objects_glue_global_249ae4, RET_INT, objects_writes_none },
    { 0x00132020u, "global_286884_field_0", sub_00132020, objects_glue_global_286884_field_0, RET_INT, objects_writes_none },
    { 0x00132050u, "global_286884_field_c", sub_00132050, objects_glue_global_286884_field_c, RET_INT, objects_writes_none },
    { 0x000D8330u, "clock_milliseconds", sub_000D8330, objects_glue_clock_milliseconds, RET_INT, objects_writes_none },
    { 0x000BAF50u, "attached_byte_29", sub_000BAF50, objects_glue_attached_byte_29, RET_INT, objects_writes_arg0_byte },
    { 0x0012CFE0u, "source_vector_or_default", sub_0012CFE0, objects_glue_source_vector_or_default, RET_INT, objects_writes_vec3_arg0 },
    { 0x000804A0u, "object_class_check_unless_flagged", sub_000804A0, objects_glue_object_class_check_unless_flagged, RET_INT, objects_writes_none },
    { 0x001083B0u, "scale_record_tick", sub_001083B0, objects_glue_scale_record_tick, RET_VOID, objects_writes_scale_record_tick },
    { 0x0009F6C0u, "state_shown", sub_0009F6C0, objects_glue_state_shown, RET_VOID, objects_writes_decline },
    { 0x0006B280u, "switched_object_set", sub_0006B280, objects_glue_switched_object_set, RET_VOID, objects_writes_decline },
    { 0x0006AF20u, "places_message", sub_0006AF20, objects_glue_places_message, RET_VOID, objects_writes_decline },
    { 0x000685A0u, "near_paths_update", sub_000685A0, objects_glue_near_paths_update, RET_VOID, objects_writes_decline },
    { 0x000884D0u, "turn_taking_step", sub_000884D0, objects_glue_turn_taking_step, RET_VOID, objects_writes_decline },
    { 0x000115F0u, "owner_animator_tick", sub_000115F0, objects_glue_owner_animator_tick, RET_VOID, objects_writes_owner_animator_tick },
    { 0x00019410u, "carried_model_step", sub_00019410, objects_glue_carried_model_step, RET_VOID, objects_writes_carried_model_step },
    { 0x0004B5B0u, "effect_model_step", sub_0004B5B0, objects_glue_effect_model_step, RET_VOID, objects_writes_effect_model_step },
    { 0x00108EA0u, "register_child_object", sub_00108EA0, objects_glue_register_child_object, RET_AL, objects_writes_register_child_object },
    { 0x0001AA10u, "clip_sequence_start_step", sub_0001AA10, objects_glue_clip_sequence_start_step, RET_VOID, objects_writes_decline },
    { 0x0001A880u, "clip_sequence_message", sub_0001A880, objects_glue_clip_sequence_message, RET_VOID, objects_writes_decline },
    { 0x00018AC0u, "sequence_host_hear", sub_00018AC0, objects_glue_sequence_host_hear, RET_VOID, objects_writes_decline },
    { 0x00018A40u, "character_play_sequence", sub_00018A40, objects_glue_character_play_sequence, RET_AL, objects_writes_decline },
    { 0x001083F0u, "helper_terms_total", sub_001083F0, objects_glue_helper_terms_total, RET_INT, objects_writes_none },
    { 0x00104760u, "forward_to_held_object", sub_00104760, objects_glue_forward_to_held_object, RET_INT, objects_writes_forward_to_held_object },
    { 0x00019F90u, "prop_parts_step", sub_00019F90, objects_glue_prop_parts_step, RET_VOID, objects_writes_decline },
    { 0x00011860u, "character_animation_step", sub_00011860, objects_glue_character_animation_step, RET_VOID, objects_writes_decline },
    { 0x000428F0u, "prop_looks_step", sub_000428F0, objects_glue_prop_looks_step, RET_VOID, objects_writes_prop_looks_step },
    { 0x0008D650u, "character_group_update", sub_0008D650, objects_glue_character_group_update, RET_VOID, objects_writes_decline },
    { 0x0008D200u, "creature_message", sub_0008D200, objects_glue_creature_message, RET_VOID, objects_writes_decline },
    { 0x0002EBB0u, "frame_group_after_physics", sub_0002EBB0, objects_glue_frame_group_after_physics, RET_VOID, objects_writes_decline },
    { 0x0002EBE0u, "frame_group_step", sub_0002EBE0, objects_glue_frame_group_step, RET_VOID, objects_writes_decline },
    { 0x0002EC20u, "frame_group_update", sub_0002EC20, objects_glue_frame_group_update, RET_VOID, objects_writes_decline },
    { 0x000760C0u, "polled_objects_poll", sub_000760C0, objects_glue_polled_objects_poll, RET_VOID, objects_writes_decline },
    { 0x00043C20u, "view_change_note", sub_00043C20, objects_glue_view_change_note, RET_VOID, objects_writes_decline },
    { 0x001095A0u, "object_event_play", sub_001095A0, objects_glue_object_event_play, RET_AL, objects_writes_decline },
    { 0x00113CB0u, "started_effect_goes_on", sub_00113CB0, objects_glue_started_effect_goes_on, RET_AL, objects_writes_started_effect_goes_on },
    { 0x00113E00u, "mode_name", sub_00113E00, objects_glue_mode_name, RET_INT, objects_writes_none },
    { 0x00111520u, "based_value_give", sub_00111520, objects_glue_based_value_give, RET_VOID, objects_writes_decline },
    { 0x00101730u, "ring_objects_tick", sub_00101730, objects_glue_ring_objects_tick, RET_VOID, objects_writes_decline },
    { 0x001048E0u, "world_game_step", sub_001048E0, objects_glue_world_game_step, RET_VOID, objects_writes_decline },
    { 0x0009B7E0u, "weapon_looks_step", sub_0009B7E0, objects_glue_weapon_looks_step, RET_VOID, objects_writes_decline },
    { 0x0001E300u, "body_after_physics", sub_0001E300, objects_glue_body_after_physics, RET_VOID, objects_writes_decline },
    { 0x00111A80u, "probe_move", sub_00111A80, objects_glue_probe_move, RET_VOID, objects_writes_decline },
    { 0x000A7790u, "ray_aim", sub_000A7790, objects_glue_ray_aim, RET_VOID, objects_writes_decline },
    { 0x00081B70u, "placement_turn", sub_00081B70, objects_glue_placement_turn, RET_VOID, objects_writes_decline },
    { 0x00104710u, "handle_change_flags", sub_00104710, objects_glue_handle_change_flags, RET_VOID, objects_writes_decline },
    { 0x0004A320u, "held_object_call", sub_0004A320, objects_glue_held_object_call, RET_VOID, objects_writes_decline },
    { 0x00104720u, "handle_move_object", sub_00104720, objects_glue_handle_move_object, RET_VOID, objects_writes_decline },
    { 0x001047D0u, "handle_call_11be20", sub_001047D0, objects_glue_handle_call_11be20, RET_VOID, objects_writes_decline },
    { 0x0010C0F0u, "attached_items_call", sub_0010C0F0, objects_glue_attached_items_call, RET_VOID, objects_writes_decline },
    { 0x0003AEF0u, "character_effect_follow", sub_0003AEF0, objects_glue_character_effect_follow, RET_VOID, objects_writes_decline },
    { 0x000DB0E0u, "kept_routine_call", sub_000DB0E0, objects_glue_kept_routine_call, RET_VOID, objects_writes_decline },
    { 0x000D2E50u, "as_resource_manager", sub_000D2E50, objects_glue_as_resource_manager, RET_INT, objects_writes_none },
    { 0x000D2480u, "voice_forget", sub_000D2480, objects_glue_voice_forget, RET_VOID, objects_writes_decline },
    { 0x000D2410u, "sound_object_finish", sub_000D2410, objects_glue_sound_object_finish, RET_VOID, objects_writes_decline },
    { 0x000DB450u, "manager_step", sub_000DB450, objects_glue_manager_step, RET_VOID, objects_writes_decline },
    { 0x000DAA50u, "lua_file_open", sub_000DAA50, objects_glue_lua_file_open, RET_INT, objects_writes_decline },
    { 0x000DAA70u, "lua_file_close", sub_000DAA70, objects_glue_lua_file_close, RET_INT, objects_writes_lua_file_close },
    { 0x00108260u, "prop_body_make", sub_00108260, objects_glue_prop_body_make, RET_INT, objects_writes_decline },
    { 0x001066B0u, "prop_late_step", sub_001066B0, objects_glue_prop_late_step, RET_VOID, objects_writes_decline },
    { 0x0008C240u, "object_do_b4_while_alive", sub_0008C240, objects_glue_object_do_b4_while_alive, RET_VOID, objects_writes_decline },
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
    { 0x000139B0u, "character_after_physics_4", sub_000139B0, objects_glue_character_after_physics_4, RET_VOID, objects_writes_decline },
    { 0x00012240u, "body_owner_test", sub_00012240, objects_glue_body_owner_test, RET_AL, objects_writes_none },
    { 0x00011380u, "character_steps_normally", sub_00011380, objects_glue_character_steps_normally, RET_AL, objects_writes_none },
    { 0x00016EA0u, "character_body_is_of_four", sub_00016EA0, objects_glue_character_body_is_of_four, RET_AL, objects_writes_none },
    { 0x00016E80u, "character_body_is_singled_out", sub_00016E80, objects_glue_character_body_is_singled_out, RET_AL, objects_writes_none },
    { 0x00017480u, "actor_description_value", sub_00017480, objects_glue_actor_description_value, RET_ST0, objects_writes_none },
    { 0x0001AF80u, "behaviour_actor_description", sub_0001AF80, objects_glue_behaviour_actor_description, RET_INT, objects_writes_none },
    { 0x0001BFE0u, "timed_behaviour_step", sub_0001BFE0, objects_glue_timed_behaviour_step, RET_VOID, objects_writes_timed_behaviour_step },
    { 0x000817C0u, "field_130_48", sub_000817C0, objects_glue_field_130_48, RET_INT, objects_writes_none },
    { 0x00082550u, "fields_30_34_equal", sub_00082550, objects_glue_fields_30_34_equal, RET_INT, objects_writes_none },
    { 0x000CE640u, "find_in_table_2c04", sub_000CE640, objects_glue_find_in_table_2c04, RET_INT, objects_writes_none },
    { 0x00035020u, "set_74_78", sub_00035020, objects_glue_set_74_78, RET_INT, objects_writes_74_78 },
    { 0x000CFCE0u, "flags_46_update", sub_000CFCE0, objects_glue_flags_46_update, RET_INT, objects_writes_flags_46 },
    { 0x000D2200u, "slot_take_or_release", sub_000D2200, objects_glue_slot_take_or_release, RET_INT, objects_writes_slot_take_or_release },
    { 0x000CFD00u, "set_kind3_vector", sub_000CFD00, objects_glue_set_kind3_vector, RET_INT, objects_writes_kind3_vector },
    { 0x000D0190u, "positioned_handle_set", sub_000D0190, objects_glue_positioned_handle_set, RET_INT, objects_writes_positioned_handle_set },
    { 0x000E27D0u, "mark_up_tree", sub_000E27D0, objects_glue_mark_up_tree, RET_INT, objects_writes_mark_up_tree },
    { 0x0011F020u, "object_nodes_update", sub_0011F020, objects_glue_object_nodes_update, RET_VOID, objects_writes_decline },
    { 0x0011D060u, "effect_parts_update", sub_0011D060, objects_glue_effect_parts_update, RET_VOID, objects_writes_decline },
    { 0x000CFB50u, "construct_232a14", sub_000CFB50, objects_glue_construct_232a14, RET_INT, objects_writes_ecx_8 },
    { 0x0003A510u, "set_vtable_228a60", sub_0003A510, objects_glue_set_vtable_228a60, RET_VOID, objects_writes_ecx_4 },
    { 0x000B8320u, "construct_230f20", sub_000B8320, objects_glue_construct_230f20, RET_INT, objects_writes_ecx_16 },
    { 0x000C7E80u, "nothing_1arg", sub_000C7E80, objects_glue_nothing_1arg, RET_VOID, objects_writes_none },
    { 0x00055CF0u, "message_55cf0", sub_00055CF0, objects_glue_message_55cf0, RET_INT, objects_writes_message_55cf0 },
    { 0x00013F60u, "angle_difference", sub_00013F60, vecmath_glue_angle_difference, RET_ST0, vecmath_writes_none },
    { 0x000D41B0u, "float_fmod", sub_000D41B0, vecmath_glue_fmod, RET_ST0, vecmath_writes_none },
    { 0x00168600u, "lanes_above_threshold", sub_00168600, vecmath_glue_lanes_above_threshold, RET_INT, vecmath_writes_arg2_word },
    { 0x00168640u, "vec4_inverse_sqrt_lanes", sub_00168640, vecmath_glue_vec4_inverse_sqrt_lanes, RET_INT, vecmath_writes_arg0_vec4 },
    { 0x000D4960u, "vec4_multiply_lanes", sub_000D4960, vecmath_glue_vec4_multiply_lanes, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x00050EA0u, "heading_set", sub_00050EA0, vecmath_glue_heading_set, RET_INT, vecmath_writes_heading_set },
    { 0x000D5A00u, "quat_multiply", sub_000D5A00, vecmath_glue_quat_multiply, RET_VOID, vecmath_writes_ecx_vec4 },
    { 0x0009E310u, "list_add_unique", sub_0009E310, containers_glue_list_add_unique, RET_INT, containers_writes_list_add },
    { 0x0002FB70u, "list_remove", sub_0002FB70, containers_glue_list_remove, RET_INT, containers_writes_list_remove },
    { 0x00065F80u, "listed_object_delete", sub_00065F80, containers_glue_listed_object_delete, RET_INT, containers_writes_listed_object_delete },
    { 0x000836E0u, "pair_array_find", sub_000836E0, containers_glue_pair_array_find, RET_INT, containers_writes_pair_array },
    { 0x00111BD0u, "dword_array_erase_a", sub_00111BD0, containers_glue_erase_111bd0, RET_INT, containers_writes_erase_111bd0 },
    { 0x00011C50u, "dword_array_erase_b", sub_00011C50, containers_glue_erase_11c50, RET_INT, containers_writes_erase_11c50 },
    { 0x000D69B0u, "mat4_inverse_rigid", sub_000D69B0, matrix_glue_inverse_rigid, RET_INT, matrix_writes_mat4 },
    { 0x000B87B0u, "vec4_normalize_fast", sub_000B87B0, matrix_glue_vec4_normalize_fast, RET_VOID, matrix_writes_vec4 },
    { 0x000909C0u, "slot_table_release", sub_000909C0, containers_glue_slot_table_release, RET_INT, containers_writes_slot_table },
    { 0x000D8660u, "slot_pool_release", sub_000D8660, containers_glue_slot_pool_release, RET_INT, containers_writes_slot_pool_release },
    { 0x000D87A0u, "slot_pool_take", sub_000D87A0, containers_glue_slot_pool_take, RET_INT, containers_writes_slot_pool_take },
    { 0x000D8850u, "slot_pool_acquire", sub_000D8850, containers_glue_slot_pool_acquire, RET_INT, containers_writes_slot_pool_acquire },
    { 0x00111590u, "slot_object_destroy", sub_00111590, containers_glue_slot_object_destroy, RET_INT, containers_writes_slot_object_destroy },
    { 0x00111620u, "slot_object_construct", sub_00111620, containers_glue_slot_object_construct, RET_INT, containers_writes_slot_object_construct },
    { 0x00114AD0u, "construct_2363d0", sub_00114AD0, containers_glue_construct_2363d0, RET_INT, containers_writes_construct_2363d0 },
    { 0x00070DB0u, "construct_object_248a10", sub_00070DB0, containers_glue_construct_object_248a10, RET_INT, containers_writes_construct_object_248a10 },
    { 0x0006C500u, "construct_22b658", sub_0006C500, containers_glue_construct_22b658, RET_INT, containers_writes_construct_22b658 },
    { 0x00052ED0u, "record_70_field_4", sub_00052ED0, objects_glue_record_70_field_4, RET_INT, objects_writes_none },
    { 0x00080740u, "linked_flag_2c", sub_00080740, objects_glue_linked_flag_2c, RET_INT, objects_writes_none },
    { 0x00139490u, "lua_is_nil", sub_00139490, objects_glue_lua_is_nil, RET_INT, objects_writes_none },
    { 0x001394B0u, "lua_is_none", sub_001394B0, objects_glue_lua_is_none, RET_INT, objects_writes_none },
    { 0x00139450u, "lua_is_table", sub_00139450, objects_glue_lua_is_table, RET_INT, objects_writes_none },
    { 0x00139410u, "lua_is_string", sub_00139410, objects_glue_lua_is_string, RET_INT, objects_writes_none },
    { 0x00139270u, "lua_unref_checked", sub_00139270, objects_glue_lua_unref, RET_VOID, objects_writes_lua_unref },
    { 0x00133F50u, "dword_array_erase_inline", sub_00133F50, containers_glue_erase_133f50, RET_INT, containers_writes_erase_133f50 },
    { 0x0019E6E0u, "probe_table_find", sub_0019E6E0, containers_glue_probe_table_find, RET_INT, containers_writes_arg0_dword },
    { 0x001A1690u, "record_table_find", sub_001A1690, containers_glue_record_table_find, RET_INT, containers_writes_arg0_dword },
    { 0x000950C0u, "dword3_array_erase", sub_000950C0, containers_glue_dword3_array_erase, RET_INT, containers_writes_dword3_array_erase },
    { 0x000FACE0u, "node_list_erase", sub_000FACE0, containers_glue_node_list_erase, RET_INT, containers_writes_node_list_erase },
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
    { 0x000D5710u, "mat3_to_quat", sub_000D5710, vecmath_glue_mat3_to_quat, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x000D5EC0u, "quat_rebuild_from_direction", sub_000D5EC0, vecmath_glue_quat_rebuild, RET_INT, vecmath_writes_ecx_vec4 },
    { 0x00104820u, "directed_object_point", sub_00104820, vecmath_glue_directed_object_point, RET_VOID, vecmath_writes_directed_object_point },
    { 0x00040890u, "dword_array_make_room", sub_00040890, containers_glue_make_room, RET_INT, containers_writes_make_room },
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
    { 0x00135EA0u, "filters_interact", sub_00135EA0, small_glue_filters_interact, RET_INT, small_writes_arg0_byte },
    { 0x00136080u, "ray_may_hit_part", sub_00136080, small_glue_ray_may_hit_part, RET_INT, small_writes_arg0_byte },
    { 0x000C0A60u, "point_velocity", sub_000C0A60, matrix_glue_point_velocity, RET_INT, matrix_writes_arg1_vec4 },
    { 0x000F9270u, "pair_set_add", sub_000F9270, containers_glue_pair_set_add, RET_INT, containers_writes_pair_set_add },
    { 0x000F9020u, "pair_set_drain", sub_000F9020, containers_glue_pair_set_drain, RET_VOID, small_writes_decline },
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
    { 0x001A1740u, "wide_keyed_span", sub_001A1740, containers_glue_wide_keyed_span, RET_ST0, containers_writes_arg0_slot },
    { 0x001A1790u, "key_list_span", sub_001A1790, containers_glue_key_list_span, RET_ST0, containers_writes_arg0_slot },
    { 0x00101530u, "text_label_place", sub_00101530, containers_glue_text_label_place, RET_VOID, containers_writes_text_label_place },
    { 0x000B7370u, "construct_extent_node", sub_000B7370, nodes_glue_construct_extent_node, RET_INT, nodes_writes_ecx_20b },
    { 0x0018D070u, "quat_scale_to_unit_xyz", sub_0018D070, matrix_glue_quat_scale_to_unit_xyz, RET_VOID, matrix_writes_arg0_vec4 },
    { 0x0006F340u, "stored_float_compare", sub_0006F340, small_glue_stored_float_compare, RET_INT, small_writes_none },
    { 0x000C82D0u, "mat3_transform3_transposed", sub_000C82D0, geometry_glue_mat3_transform3_transposed, RET_VOID, geometry_writes_ecx_48 },
    { 0x000C8380u, "mat3_change_frame", sub_000C8380, geometry_glue_mat3_change_frame, RET_INT, geometry_writes_ecx_48 },
    { 0x000951B0u, "timed_list_age", sub_000951B0, containers_glue_timed_list_age, RET_VOID, containers_writes_timed_list_age },
    { 0x0003C2F0u, "id_timer_list_age", sub_0003C2F0, lists_glue_id_timer_list_age, RET_VOID, lists_writes_id_timer_list_age },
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
    { 0x0012C3E0u, "offset_body_position", sub_0012C3E0, small_glue_offset_body_position, RET_VOID, small_writes_offset_body_position },
    { 0x000112D0u, "actor_member_current", sub_000112D0, small_glue_actor_member_current, RET_INT, small_writes_none },
    { 0x00135620u, "forward_to_held", sub_00135620, small_glue_forward_to_held, RET_INT, small_writes_forward_to_held },
    { 0x001327F0u, "kept_body_position", sub_001327F0, small_glue_kept_body_position, RET_VOID, small_writes_kept_body_position },
    { 0x0012BA20u, "character_feet", sub_0012BA20, small_glue_character_feet, RET_VOID, small_writes_character_feet },
    { 0x0012BA80u, "character_put_feet", sub_0012BA80, small_glue_character_put_feet, RET_VOID, small_writes_decline },
    { 0x00124980u, "body_pair_position", sub_00124980, small_glue_body_pair_position, RET_VOID, small_writes_body_pair_position },
    { 0x001249E0u, "body_pair_orientation", sub_001249E0, small_glue_body_pair_orientation, RET_VOID, small_writes_body_pair_orientation },
    { 0x00135600u, "led_proxy_place", sub_00135600, small_glue_led_proxy_place, RET_VOID, small_writes_decline },
    { 0x00135630u, "led_proxy_turn", sub_00135630, small_glue_led_proxy_turn, RET_VOID, small_writes_decline },
    { 0x000AC230u, "heap_sift_up", sub_000AC230, containers_glue_heap_sift_up, RET_INT, containers_writes_heap_sift_up },
    { 0x000AC190u, "heap_pop", sub_000AC190, containers_glue_heap_pop, RET_INT, containers_writes_heap_pop },
    { 0x0005A280u, "clock_seconds", sub_0005A280, objects_glue_clock_seconds, RET_ST0, small_writes_none },
    { 0x000B8B00u, "vec3_no_nan", sub_000B8B00, vecmath_glue_vec3_no_nan, RET_INT, vecmath_writes_arg0_byte },
    { 0x00165040u, "const_15", sub_00165040, small_glue_const_15, RET_INT, small_writes_none },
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
    { 0x0008C190u, "type_flag_3_clear", sub_0008C190, small_glue_type_flag_3_clear, RET_INT, small_writes_none },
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
    { 0x000E5FF0u, "handle_owner_set_handle", sub_000E5FF0, handles_glue_handle_owner_set_handle, RET_INT, handles_writes_handle_owner_set_handle },
    { 0x000E5F30u, "shared_state_copy", sub_000E5F30, handles_glue_shared_state_copy, RET_INT, handles_writes_shared_state_copy },
    { 0x000E5B70u, "state_record_copy_construct", sub_000E5B70, handles_glue_state_record_copy_construct, RET_INT, handles_writes_state_record_copy_construct },
    { 0x000E6430u, "handle_release_use", sub_000E6430, handles_glue_handle_release_use, RET_INT, handles_writes_handle_release_use },
    { 0x000E60E0u, "state_record_destroy", sub_000E60E0, handles_glue_state_record_destroy, RET_VOID, handles_writes_state_record_destroy },
    { 0x000CE9A0u, "held_entries_resolve", sub_000CE9A0, handles_glue_held_entries_resolve, RET_VOID, handles_writes_decline },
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
    { 0x000F8110u, "bitstream_read", sub_000F8110, memory_glue_bitstream_read, RET_INT, memory_writes_ecx_5 },
    { 0x000DA4D0u, "heap_alloc", sub_000DA4D0, memory_glue_heap_alloc, RET_INT, memory_writes_heap_alloc },
    { 0x000DA760u, "heap_free", sub_000DA760, memory_glue_heap_free, RET_INT, memory_writes_heap_free },
    { 0x0006B710u, "heap_dealloc", sub_0006B710, memory_glue_heap_dealloc, RET_INT, memory_writes_heap_dealloc },
    { 0x000D97F0u, "heap_alloc_or_grow", sub_000D97F0, memory_glue_heap_alloc_or_grow, RET_INT, memory_writes_heap_alloc_or_grow },
    { 0x000D98A0u, "heap_construct_with_region", sub_000D98A0, memory_glue_heap_construct_with_region, RET_INT, memory_writes_heap_construct_with_region },
    { 0x0006B6F0u, "heap_alloc_16", sub_0006B6F0, memory_glue_heap_alloc_16, RET_INT, memory_writes_heap_alloc_16 },
    { 0x000B9F30u, "vector_reserve", sub_000B9F30, memory_glue_vector_reserve, RET_INT, memory_writes_vector_reserve },
    { 0x000B9FA0u, "vector_reserve_double", sub_000B9FA0, memory_glue_vector_reserve_double, RET_INT, memory_writes_vector_reserve_double },
    { 0x000BC370u, "vector_push", sub_000BC370, memory_glue_vector_push, RET_INT, memory_writes_vector_push },
    { 0x00181520u, "vector_manager_alloc", sub_00181520, memory_glue_vector_manager_alloc, RET_INT, memory_writes_vector_manager_alloc },
    { 0x000DA8B0u, "heap_alloc_fixed", sub_000DA8B0, memory_glue_heap_alloc_fixed, RET_INT, memory_writes_heap_alloc_fixed },
    { 0x00038120u, "dword_vector_init", sub_00038120, memory_glue_dword_vector_init, RET_INT, memory_writes_dword_vector_init },
    { 0x00095220u, "triple_vector_init", sub_00095220, memory_glue_triple_vector_init, RET_INT, memory_writes_triple_vector_init },
    { 0x0005A200u, "record_table_init", sub_0005A200, memory_glue_record_table_init, RET_INT, memory_writes_record_table_init },
    { 0x00039020u, "keyed_dword_vector_init", sub_00039020, memory_glue_keyed_dword_vector_init, RET_INT, memory_writes_keyed_dword_vector_init },
    { 0x000896C0u, "class_22e94c_init", sub_000896C0, memory_glue_class_22e94c_init, RET_INT, memory_writes_class_22e94c_init },
    { 0x0008DBB0u, "class_22eddc_init", sub_0008DBB0, memory_glue_class_22eddc_init, RET_INT, memory_writes_class_22eddc_init },
    { 0x00097140u, "triple_vector_pair_create", sub_00097140, memory_glue_triple_vector_pair_create, RET_INT, memory_writes_triple_vector_pair_create },
    { 0x000E4770u, "vector_table_init", sub_000E4770, memory_glue_vector_table_init, RET_INT, memory_writes_vector_table_init },
    { 0x00108F20u, "object_108f20_init", sub_00108F20, memory_glue_object_108f20_init, RET_INT, memory_writes_object_108f20_init },
    { 0x0001EB70u, "class_227378_init", sub_0001EB70, memory_glue_class_227378_init, RET_INT, memory_writes_class_227378_init },
    { 0x000C70B0u, "one_list_append", sub_000C70B0, memory_glue_one_list_append, RET_INT, memory_writes_one_list_append },
    { 0x000BB160u, "fourth_list_append", sub_000BB160, memory_glue_fourth_list_append, RET_INT, memory_writes_fourth_list_append },
    { 0x000BB1A0u, "third_list_append", sub_000BB1A0, memory_glue_third_list_append, RET_INT, memory_writes_third_list_append },
    { 0x000BBB70u, "third_list_close_up", sub_000BBB70, memory_glue_third_list_close_up, RET_VOID, memory_writes_third_list_close_up },
    { 0x000BBC50u, "three_lists_close_up", sub_000BBC50, memory_glue_three_lists_close_up, RET_VOID, memory_writes_three_lists_close_up },
    { 0x000BB1E0u, "second_list_append", sub_000BB1E0, memory_glue_second_list_append, RET_INT, memory_writes_second_list_append },
    { 0x000BB220u, "first_list_append", sub_000BB220, memory_glue_first_list_append, RET_INT, memory_writes_first_list_append },
    { 0x00132310u, "entity_holder_take_listener", sub_00132310, memory_glue_entity_holder_take_listener, RET_VOID, memory_writes_entity_holder_take_listener },
    { 0x000C35C0u, "keyed_pairs_add", sub_000C35C0, memory_glue_keyed_pairs_add, RET_VOID, memory_writes_keyed_pairs_add },
    { 0x000C3550u, "keyed_pairs_copy", sub_000C3550, memory_glue_keyed_pairs_copy, RET_VOID, memory_writes_keyed_pairs_copy },
    { 0x000C4640u, "body_group_add", sub_000C4640, memory_glue_body_group_add, RET_VOID, memory_writes_body_group_add },
    { 0x000BB0A0u, "search_clear_forward", sub_000BB0A0, memory_glue_search_clear_forward, RET_INT, memory_writes_search_clear_forward },
    { 0x000BB050u, "search_clear_mid", sub_000BB050, memory_glue_search_clear_88, RET_INT, memory_writes_search_clear_88 },
    { 0x000BB000u, "search_clear_high", sub_000BB000, memory_glue_search_clear_94, RET_INT, memory_writes_search_clear_94 },
    { 0x00097600u, "vector_ensure_capacity", sub_00097600, memory_glue_vector_ensure_capacity, RET_INT, memory_writes_vector_ensure_capacity },
    { 0x00063B40u, "triple_vector_ensure_capacity", sub_00063B40, memory_glue_triple_vector_ensure_capacity, RET_VOID, memory_writes_triple_vector_ensure_capacity },
    { 0x00064270u, "triple_vector_open_gap", sub_00064270, memory_glue_triple_vector_open_gap, RET_VOID, memory_writes_triple_vector_open_gap },
    { 0x000D8970u, "quad_vector_open_gap", sub_000D8970, memory_glue_quad_vector_open_gap, RET_VOID, memory_writes_quad_vector_open_gap },
    { 0x000CB8E0u, "vector8_ensure_capacity", sub_000CB8E0, memory_glue_vector8_ensure_capacity, RET_VOID, memory_writes_vector8_ensure_capacity },
    { 0x000CBA30u, "vector2_ensure_capacity", sub_000CBA30, memory_glue_vector2_ensure_capacity, RET_VOID, memory_writes_vector2_ensure_capacity },
    { 0x000CB970u, "vector18_ensure_capacity", sub_000CB970, memory_glue_vector18_ensure_capacity, RET_VOID, memory_writes_vector18_ensure_capacity },
    { 0x000CBDC0u, "vector8_gap_open", sub_000CBDC0, memory_glue_vector8_gap_open, RET_VOID, memory_writes_vector8_gap_open },
    { 0x000CBE80u, "vector18_gap_open", sub_000CBE80, memory_glue_vector18_gap_open, RET_VOID, memory_writes_vector18_gap_open },
    { 0x000E46F0u, "owned_vector_ensure_capacity", sub_000E46F0, memory_glue_owned_vector_ensure_capacity, RET_INT, memory_writes_owned_vector_ensure_capacity },
    { 0x0005C370u, "vector_shift_insert", sub_0005C370, memory_glue_vector_shift_insert, RET_INT, memory_writes_vector_shift_insert },
    { 0x00129840u, "owned_vector_open_gap", sub_00129840, memory_glue_owned_vector_open_gap, RET_VOID, memory_writes_owned_vector_open_gap },
    { 0x00095D50u, "word_vector_insert_run", sub_00095D50, memory_glue_word_vector_insert_run, RET_INT, objects_writes_decline },
    { 0x00049F60u, "vector_9c_append", sub_00049F60, memory_glue_vector_9c_append, RET_INT, memory_writes_vector_9c_append },
    { 0x00089640u, "vector_04_append", sub_00089640, memory_glue_vector_04_append, RET_INT, memory_writes_vector_04_append },
    { 0x00095DC0u, "vector_append_at", sub_00095DC0, memory_glue_vector_append_at, RET_INT, memory_writes_vector_append_at },
    { 0x00095EE0u, "record_keeper_add", sub_00095EE0, memory_glue_record_keeper_add, RET_VOID, objects_writes_decline },
    { 0x0002FDD0u, "vector_append_from", sub_0002FDD0, memory_glue_vector_append_from, RET_INT, memory_writes_vector_append_at },
    { 0x00038A20u, "vector_insert_at", sub_00038A20, memory_glue_vector_insert_at, RET_INT, memory_writes_vector_insert_at },
    { 0x0006EA40u, "vector_insert_range", sub_0006EA40, memory_glue_vector_insert_range, RET_INT, memory_writes_vector_insert_range },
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
    { 0x000F25F0u, "construct_234e24", sub_000F25F0, classes_glue_construct_234e24, RET_INT, classes_writes_ecx_3d },
    { 0x000E0090u, "drawn_state_make", sub_000E0090, classes_glue_drawn_state_make, RET_INT, classes_writes_drawn_state_make },
    { 0x000E00B0u, "parted_mesh_make", sub_000E00B0, classes_glue_parted_mesh_make, RET_INT, classes_writes_parted_mesh_make },
    { 0x000F86E0u, "class_2350a4_destroy", sub_000F86E0, classes_glue_class_2350a4_destroy, RET_VOID, classes_writes_decline },
    { 0x000C3A10u, "add_14", sub_000C3A10, leaves_glue_add_14, RET_INT, leaves_writes_ecx_14_4 },
    { 0x000FBFF0u, "list_move_to_tail", sub_000FBFF0, lists_glue_list_move_to_tail, RET_INT, lists_writes_list_move_to_tail },
    { 0x000F8160u, "bitstream_read_bytes", sub_000F8160, memory_glue_bitstream_read_bytes, RET_INT, memory_writes_bitstream_read_bytes },
    { 0x000F8250u, "runs_unpack", sub_000F8250, memory_glue_runs_unpack, RET_INT, memory_writes_runs_unpack },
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
    { 0x00075470u, "construct_thread_pool", sub_00075470, lists_glue_construct_thread_pool, RET_INT, lists_writes_construct_thread_pool },
    { 0x0008C370u, "is_one_of_four_ids_b", sub_0008C370, ids_glue_is_one_of_four_ids_b, RET_INT, leaves_writes_none },
    { 0x001161B0u, "reset_114", sub_001161B0, classes_glue_reset_114, RET_INT, classes_writes_ecx_114_20 },
    { 0x000FBC60u, "set_flag_4", sub_000FBC60, leaves_glue_set_flag_4, RET_INT, leaves_writes_set_flag_4 },
    { 0x000C0A40u, "set_vec4_40", sub_000C0A40, leaves_glue_set_vec4_40, RET_INT, leaves_writes_ecx_40_16 },
    { 0x00089870u, "table_249ae0_at", sub_00089870, arrays_glue_table_249ae0_at, RET_INT, leaves_writes_none },
    { 0x00089850u, "index_below_3", sub_00089850, arrays_glue_index_below_3, RET_INT, leaves_writes_none },
    { 0x0010C4D0u, "construct_two_lists", sub_0010C4D0, lists_glue_construct_two_lists, RET_INT, lists_writes_ecx_30b },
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
    { 0x000F8CF0u, "list_erase_range", sub_000F8CF0, lists_glue_list_erase_range, RET_INT, lists_writes_list_erase_range },
    { 0x000B9690u, "array_at_offset", sub_000B9690, arrays_glue_array_at_offset, RET_INT, leaves_writes_none },
    { 0x000C0330u, "get_pair_60", sub_000C0330, leaves_glue_get_pair_60, RET_INT, leaves_writes_arg0_32 },
    { 0x00093C90u, "construct_owner_scale", sub_00093C90, classes_glue_construct_owner_scale, RET_INT, classes_writes_ecx_11 },
    { 0x000CFE90u, "retarget", sub_000CFE90, timing_glue_retarget, RET_INT, timing_writes_retarget },
    { 0x000CFF00u, "loop_time_set", sub_000CFF00, timing_glue_loop_time_set, RET_VOID, timing_writes_loop_time_set },
    { 0x00082340u, "time_since_stamp", sub_00082340, timing_glue_time_since_stamp, RET_ST0, small_writes_none },
    { 0x0010BEB0u, "targets_retarget_now", sub_0010BEB0, timing_glue_targets_retarget_now, RET_INT, timing_writes_targets_retarget_now },
    { 0x0010BF40u, "targets_bias", sub_0010BF40, timing_glue_targets_bias, RET_INT, timing_writes_targets_bias },
    { 0x0010EA10u, "random_triple_set", sub_0010EA10, rng_glue_random_triple_set, RET_INT, rng_writes_random_triple_set },
    { 0x0010C140u, "targets_emit", sub_0010C140, timing_glue_targets_emit, RET_AL, timing_writes_targets_emit },
    { 0x000C39E0u, "sub_delta", sub_000C39E0, leaves_glue_sub_delta, RET_INT, leaves_writes_ecx_c_16 },
    { 0x000D3C80u, "construct_23360c", sub_000D3C80, classes_glue_construct_23360c, RET_INT, classes_writes_ecx_81 },
    { 0x000B9170u, "on_chain_c", sub_000B9170, lists_glue_on_chain_c, RET_INT, leaves_writes_arg0_byte },
    { 0x000C2750u, "set_2c_ec", sub_000C2750, leaves_glue_set_2c_ec, RET_INT, leaves_writes_set_2c_ec },
    { 0x000C28D0u, "inverse_scale", sub_000C28D0, geometry_glue_inverse_scale, RET_INT, leaves_writes_ecx_e0_16 },
    { 0x000C8680u, "scale_block_c8680", sub_000C8680, geometry_glue_scale_block_c8680, RET_INT, geometry_writes_scale_block_c8680 },
    { 0x000FBF90u, "list_move_to_head", sub_000FBF90, lists_glue_list_move_to_head, RET_INT, lists_writes_list_move_to_head },
    { 0x000B9350u, "construct_23109c", sub_000B9350, nodes_glue_construct_23109c, RET_INT, leaves_writes_ecx_28b },
    { 0x000BB0F0u, "clear_dword_60", sub_000BB0F0, arrays_glue_clear_dword_60, RET_INT, arrays_writes_clear_dword_60 },
    { 0x000DA800u, "block_usable_size", sub_000DA800, memory_glue_block_usable_size, RET_INT, leaves_writes_none },
    { 0x000E63C0u, "handle_alloc", sub_000E63C0, handles_glue_handle_alloc, RET_INT, handles_writes_handle_alloc },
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
    { 0x00021380u, "wrap_21380", sub_00021380, geometry_glue_wrap_21380, RET_ST0, leaves_writes_none },
    { 0x000E33D0u, "hash_insert", sub_000E33D0, arrays_glue_hash_insert, RET_INT, arrays_writes_hash_insert },
    { 0x000DB5E0u, "mode16_handlers", sub_000DB5E0, leaves_glue_mode16_handlers, RET_INT, leaves_writes_mode16_handlers },
    { 0x0011D740u, "reset_c4", sub_0011D740, classes_glue_reset_c4, RET_INT, classes_writes_ecx_c4_16 },
    { 0x00188840u, "construct_23e03c", sub_00188840, nodes_glue_construct_23e03c, RET_INT, nodes_writes_construct_23e03c },
    { 0x000B9C20u, "string_starts_with", sub_000B9C20, memory_glue_string_starts_with, RET_INT, leaves_writes_arg0_byte },
    { 0x000D7870u, "copy_rows3x3", sub_000D7870, geometry_glue_copy_rows3x3, RET_INT, leaves_writes_ecx_2c },
    { 0x0011D500u, "construct_236bcc", sub_0011D500, classes_glue_construct_236bcc, RET_INT, leaves_writes_ecx_8 },
    { 0x001163B0u, "release_to_free_list", sub_001163B0, lists_glue_release_to_free_list, RET_INT, lists_writes_release_to_free_list },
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
    { 0x0010DBD0u, "vertex_part_end2", sub_0010DBD0, vertex_glue_vertex_part_end2, RET_INT, leaves_writes_none },
    { 0x00112E90u, "set_14_if_changed", sub_00112E90, leaves_glue_set_14_if_changed, RET_INT, leaves_writes_ecx_14_4 },
    { 0x0004C060u, "global_25fcec_chain", sub_0004C060, globals_glue_global_25fcec_chain, RET_INT, leaves_writes_none },
    { 0x000C0B00u, "copy_30_c0", sub_000C0B00, leaves_glue_copy_30_c0, RET_INT, leaves_writes_arg0_30_90 },
    { 0x000C6AE0u, "construct_2320d8", sub_000C6AE0, nodes_glue_construct_2320d8, RET_INT, leaves_writes_ecx_12c },
    { 0x000D0960u, "slot_2789b0_claim", sub_000D0960, handles_glue_slot_2789b0_claim, RET_INT, handles_writes_slot_2789b0_claim },
    { 0x000D7F40u, "cubic_segment_setup", sub_000D7F40, geometry_glue_cubic_segment_setup, RET_INT, leaves_writes_ecx_18b },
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
    { 0x000FD7A0u, "list_drop_last", sub_000FD7A0, lists_glue_list_drop_last, RET_INT, lists_writes_list_drop_last },
    { 0x000FF3C0u, "set_flag_4_record", sub_000FF3C0, records_glue_set_flag_4_record, RET_INT, records_writes_set_flag_4_record },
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
    { 0x00097C00u, "clear_34_37", sub_00097C00, leaves_glue_clear_34_37, RET_INT, leaves_writes_ecx_34_4 },
    { 0x000B9660u, "first_nonzero_index", sub_000B9660, arrays_glue_first_nonzero_index, RET_INT, leaves_writes_none },
    { 0x000BB6E0u, "set_vec4_e0", sub_000BB6E0, leaves_glue_set_vec4_e0, RET_INT, leaves_writes_ecx_e0_16 },
    { 0x000D7610u, "exchange_250a5c_44", sub_000D7610, globals_glue_exchange_250a5c_44, RET_INT, globals_writes_exchange_250a5c_44 },
    { 0x000D81F0u, "global_250a9c_edge", sub_000D81F0, globals_glue_global_250a9c_edge, RET_INT, leaves_writes_none },
    { 0x000D94E0u, "teardown_23389c", sub_000D94E0, lists_glue_teardown_23389c, RET_INT, lists_writes_teardown_23389c },
    { 0x000E7810u, "construct_23417c", sub_000E7810, classes_glue_construct_23417c, RET_INT, classes_writes_ecx_1a },
    { 0x000E7830u, "destroy_23417c", sub_000E7830, classes_glue_destroy_23417c, RET_INT, classes_writes_destroy_23417c },
    { 0x000E50D0u, "delete_23417c", sub_000E50D0, classes_glue_delete_23417c, RET_INT, classes_writes_delete_23417c },
    { 0x000E97A0u, "destroy_234cbc", sub_000E97A0, classes_glue_destroy_234cbc, RET_INT, classes_writes_destroy_234cbc },
    { 0x000FF110u, "record_248_has_8", sub_000FF110, records_glue_record_248_has_8, RET_INT, leaves_writes_none },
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
    { 0x000FDAC0u, "queue_deliver_all", sub_000FDAC0, lists_glue_queue_deliver_all, RET_VOID, objects_writes_decline },
    { 0x000FDEC0u, "attached_object_change", sub_000FDEC0, lists_glue_attached_object_change, RET_VOID, lists_writes_attached_object_change },
    { 0x0006B470u, "record_list_create", sub_0006B470, lists_glue_record_list_create, RET_INT, lists_writes_record_list_create },
    { 0x000F9F90u, "callback_list_append", sub_000F9F90, lists_glue_callback_list_append, RET_INT, lists_writes_callback_list_append },
    { 0x000FAE50u, "keyed_record_get", sub_000FAE50, lists_glue_keyed_record_get, RET_INT, lists_writes_keyed_record_get },
    { 0x0001E820u, "value_key_table_lookup", sub_0001E820, arrays_glue_value_key_table_lookup, RET_INT, arrays_writes_value_key_table_lookup },
    { 0x00042BF0u, "entries_amount_total", sub_00042BF0, arrays_glue_entries_amount_total, RET_ST0, leaves_writes_none },
    { 0x0008A5B0u, "keyed_entry12_find", sub_0008A5B0, arrays_glue_keyed_entry12_find, RET_INT, leaves_writes_arg0_4 },
    { 0x000E1660u, "view_project_point", sub_000E1660, view_glue_project_point, RET_INT, view_writes_project_point },
    { 0x0005FA40u, "segment_bar_step", sub_0005FA40, view_glue_segment_bar_step, RET_VOID, view_writes_segment_bar_step },
    { 0x00061D90u, "marker_put_over", sub_00061D90, view_glue_marker_put_over, RET_VOID, view_writes_decline },
    { 0x00063000u, "hud_present_reticle", sub_00063000, view_glue_hud_present_reticle, RET_INT, view_writes_nothing },
    { 0x0006F440u, "hud_condition_shows", sub_0006F440, view_glue_hud_condition_shows, RET_INT, view_writes_nothing },
    { 0x000E9920u, "camera_view_setup", sub_000E9920, camera_glue_view_setup, RET_VOID, camera_writes_view_setup },
    { 0x000F5790u, "lens_aim_node", sub_000F5790, camera_glue_lens_aim_node, RET_INT, camera_writes_lens_aim_node },
    { 0x001133E0u, "camera_effects_apply", sub_001133E0, camera_glue_effects_apply, RET_VOID, camera_writes_decline },
    { 0x001138E0u, "camera_effect_add", sub_001138E0, camera_glue_effect_add, RET_INT, camera_writes_effect_add },
    { 0x00113750u, "camera_manager_message", sub_00113750, camera_glue_manager_message, RET_VOID, camera_writes_decline },
    { 0x0004C920u, "camera_state_machine_step", sub_0004C920, camera_follow_glue_state_step, RET_VOID, camera_follow_writes_decline },
    { 0x0009F490u, "noted_states_step", sub_0009F490, camera_follow_glue_noted_states_step, RET_VOID, camera_follow_writes_decline },
    { 0x0009F450u, "noted_states_message", sub_0009F450, camera_follow_glue_noted_states_message, RET_VOID, camera_follow_writes_decline },
    { 0x0004CBE0u, "camera_state_ask", sub_0004CBE0, camera_follow_glue_state_ask, RET_VOID, camera_follow_writes_state_ask },
    { 0x00080880u, "player_focus", sub_00080880, camera_follow_glue_player_focus, RET_VOID, camera_follow_writes_decline },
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
    { 0x000CE830u, "probe_table_value", sub_000CE830, containers_glue_probe_table_value, RET_INT, containers_writes_arg0_dword },
    { 0x000E6020u, "owner_set_ready_value", sub_000E6020, handles_glue_owner_set_ready_value, RET_INT, handles_writes_owner_set_ready_value },
    { 0x000F0580u, "owner_list_set_ready_value", sub_000F0580, handles_glue_owner_list_set_ready_value, RET_INT, handles_writes_owner_list_set_ready_value },
    { 0x000F0660u, "optional_owner_list_set_ready_value", sub_000F0660, handles_glue_optional_owner_list_set_ready_value, RET_INT, handles_writes_optional_owner_list_set_ready_value },
    { 0x000F0D10u, "mesh_owners_ready", sub_000F0D10, handles_glue_mesh_owners_ready, RET_INT, handles_writes_mesh_owners_ready },
    { 0x000E6E20u, "patch_owners_ready", sub_000E6E20, handles_glue_patch_owners_ready, RET_INT, handles_writes_patch_owners_ready },
    { 0x0007E570u, "controller_query", sub_0007E570, abilities_glue_controller_query, RET_INT, leaves_writes_none },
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
    { 0x000B80F0u, "sphere_bounds", sub_000B80F0, matrix_glue_sphere_bounds, RET_INT, matrix_writes_sphere_bounds },
    { 0x000C0900u, "body_set_position", sub_000C0900, matrix_glue_body_set_position, RET_INT, matrix_writes_body_set_position },
    { 0x000C09A0u, "body_set_orientation", sub_000C09A0, matrix_glue_body_set_orientation, RET_INT, matrix_writes_body_set_orientation },
    { 0x000C0950u, "body_set_translation", sub_000C0950, matrix_glue_body_set_translation, RET_INT, matrix_writes_body_set_translation },
    { 0x00011B10u, "set_position_in_world", sub_00011B10, small_glue_set_position_in_world, RET_VOID, small_writes_set_position_in_world },
    { 0x000F3010u, "contact_apply", sub_000F3010, contact_glue_apply, RET_INT, contact_writes_apply },
    { 0x0005D910u, "contact_tell_side", sub_0005D910, contact_glue_tell_side, RET_VOID, contact_writes_tell_side },
    { 0x00134810u, "contact_relative_speed", sub_00134810, contact_glue_relative_speed, RET_VOID, contact_writes_relative_speed },
    { 0x0007D660u, "contact_array_open_gap", sub_0007D660, contact_glue_array_open_gap, RET_VOID, contact_writes_array_open_gap },
    { 0x00133FB0u, "contact_array_close_gap", sub_00133FB0, contact_glue_array_close_gap, RET_INT, contact_writes_array_close_gap },
    { 0x0005E060u, "listener_flush", sub_0005E060, contact_glue_listener_flush, RET_VOID, contact_writes_decline },
    { 0x0005E430u, "listener_tell_later", sub_0005E430, contact_glue_listener_tell_later, RET_VOID, contact_writes_decline },
    { 0x00063BF0u, "touch_list_try", sub_00063BF0, contact_glue_touch_list_try, RET_VOID, contact_writes_decline },
    { 0x00064380u, "touch_chain_try", sub_00064380, contact_glue_touch_chain_try, RET_VOID, contact_writes_decline },
    { 0x00064020u, "view_sweep_follow_camera", sub_00064020, contact_glue_view_sweep_follow_camera, RET_VOID, contact_writes_view_sweep_follow_camera },
    { 0x00063A70u, "view_sweep_choose_kinds", sub_00063A70, contact_glue_view_sweep_choose_kinds, RET_VOID, contact_writes_view_sweep_choose_kinds },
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
    { 0x000C2730u, "motion_set_mass", sub_000C2730, contact_glue_motion_set_mass, RET_INT, contact_writes_motion_set_mass },
    { 0x001329E0u, "entity_body_release", sub_001329E0, contact_glue_entity_body_release, RET_VOID, contact_writes_decline },
    { 0x000C0290u, "phantom_tell_entered", sub_000C0290, contact_glue_phantom_tell_entered, RET_INT, contact_writes_decline },
    { 0x000C02F0u, "phantom_tell_left", sub_000C02F0, contact_glue_phantom_tell_left, RET_VOID, contact_writes_decline },
    { 0x000C04C0u, "box_phantom_object_left", sub_000C04C0, contact_glue_box_phantom_object_left, RET_VOID, contact_writes_decline },
    { 0x000C0530u, "box_phantom_object_entered", sub_000C0530, contact_glue_box_phantom_object_entered, RET_VOID, contact_writes_decline },
    { 0x000C5890u, "world_tell_body_added", sub_000C5890, contact_glue_world_tell_body_added, RET_VOID, contact_writes_decline },
    { 0x000C5F10u, "world_tell_step_done", sub_000C5F10, contact_glue_world_tell_step_done, RET_VOID, contact_writes_decline },
    { 0x000C5FB0u, "world_tell_collision_done", sub_000C5FB0, contact_glue_world_tell_collision_done, RET_VOID, contact_writes_decline },
    { 0x000C5C50u, "world_tell_contact", sub_000C5C50, contact_glue_world_tell_contact, RET_VOID, contact_writes_decline },
    { 0x000C3920u, "body_tell_contact", sub_000C3920, contact_glue_body_tell_contact, RET_VOID, contact_writes_decline },
    { 0x00123EE0u, "swept_mover_fit_phantom", sub_00123EE0, contact_glue_swept_mover_fit_phantom, RET_VOID, contact_writes_decline },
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
    { 0x0001AFD0u, "construct_226e60", sub_0001AFD0, classes_glue_construct_226e60, RET_INT, classes_writes_construct_226e60 },
    { 0x000CFB60u, "destroy_232a14", sub_000CFB60, objects_glue_destroy_232a14, RET_INT, objects_writes_destroy_232a14 },
    { 0x0008AD10u, "sorted_pair_table_find", sub_0008AD10, containers_glue_sorted_pair_table_find, RET_INT, containers_writes_sorted_pair_table_find },
    { 0x00094D00u, "inline_array24_clear", sub_00094D00, containers_glue_inline_array24_clear, RET_INT, containers_writes_inline_array24_clear },
    { 0x0001AF40u, "destroy_226e60", sub_0001AF40, containers_glue_destroy_226e60, RET_INT, containers_writes_destroy_226e60 },
    { 0x000299B0u, "destroy_22803c", sub_000299B0, containers_glue_destroy_22803c, RET_INT, containers_writes_destroy_226e60 },
    { 0x0001C630u, "state_delete", sub_0001C630, containers_glue_state_delete, RET_INT, containers_writes_state_delete },
    { 0x0001C260u, "state_with_part_delete", sub_0001C260, containers_glue_state_with_part_delete, RET_INT, containers_writes_state_with_part_delete },
    { 0x00029480u, "state_227fe8_delete", sub_00029480, containers_glue_state_227fe8_delete, RET_INT, containers_writes_state_with_part_delete },
    { 0x00139470u, "lua_is_userdata", sub_00139470, objects_glue_lua_is_userdata, RET_INT, objects_writes_none },
    { 0x001393F0u, "lua_is_function", sub_001393F0, objects_glue_lua_is_function, RET_INT, objects_writes_none },
    { 0x000D7430u, "oriented_box_set", sub_000D7430, geometry_glue_oriented_box_set, RET_INT, geometry_writes_oriented_box_set },
    { 0x000D6DA0u, "oriented_box_transform", sub_000D6DA0, geometry_glue_oriented_box_transform, RET_VOID, geometry_writes_oriented_box_set },
    { 0x0005F840u, "box_screen_place", sub_0005F840, geometry_glue_box_screen_place, RET_VOID, geometry_writes_box_screen_place },
    { 0x0001EDB0u, "sorted_value_key_insert", sub_0001EDB0, containers_glue_sorted_value_key_insert, RET_INT, containers_writes_sorted_value_key_insert },
    { 0x000AADB0u, "lod_measure_squared", sub_000AADB0, lod_glue_measure_squared, RET_ST0, lod_writes_measure_squared },
    { 0x000AB360u, "placed_wanted", sub_000AB360, lod_glue_placed_wanted, RET_AL, lod_writes_placed_wanted },
    { 0x000AB240u, "placed_put_away", sub_000AB240, lod_glue_placed_put_away, RET_VOID, lod_writes_decline },
    { 0x000F31F0u, "level_ready", sub_000F31F0, lod_glue_level_ready, RET_AL, lod_writes_decline },
    { 0x000F33B0u, "model_level_ready", sub_000F33B0, lod_glue_model_level_ready, RET_AL, lod_writes_decline },
    { 0x000F3430u, "level_model_make_state", sub_000F3430, lod_glue_level_model_make_state, RET_INT, lod_writes_decline },
    { 0x000F32E0u, "level_meshes_update_bounds", sub_000F32E0, lod_glue_level_meshes_update_bounds, RET_VOID, lod_writes_level_meshes_update_bounds },
    { 0x000E23A0u, "drawn_node_destroy", sub_000E23A0, lod_glue_drawn_node_destroy, RET_VOID, lod_writes_decline },
    { 0x000E1A90u, "nodes_delete", sub_000E1A90, lod_glue_nodes_delete, RET_INT, lod_writes_decline },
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
    { 0x000EF100u, "mesh_shadow_draw", sub_000EF100, draw_glue_mesh_shadow_draw, RET_VOID, draw_writes_mesh_shadow_draw },
    { 0x000EDE70u, "skinned_shadow_draw", sub_000EDE70, draw_glue_skinned_shadow_draw, RET_VOID, draw_writes_skinned_shadow_draw },
    { 0x000EE2F0u, "skin_draw", sub_000EE2F0, draw_glue_skin_draw, RET_VOID, draw_writes_skin_draw },
    { 0x000EE790u, "skin_draw_depth", sub_000EE790, draw_glue_skin_draw_depth, RET_VOID, draw_writes_skin_draw_depth },
    { 0x000E1900u, "pose_matrices_allocate", sub_000E1900, draw_glue_pose_matrices_allocate, RET_VOID, draw_writes_decline },
    { 0x000F75B0u, "bone_parts_shadow_draw", sub_000F75B0, draw_glue_bone_parts_shadow_draw, RET_VOID, draw_writes_decline },
    { 0x000F72A0u, "bone_parts_prepare", sub_000F72A0, draw_glue_bone_parts_prepare, RET_AL, draw_writes_decline },
    { 0x000E7150u, "sky_draw", sub_000E7150, draw_glue_sky_draw, RET_VOID, draw_writes_sky_draw },
    { 0x000F1B00u, "particles_draw", sub_000F1B00, draw_glue_particles_draw, RET_VOID, draw_writes_particles_draw },
    { 0x000E7970u, "model_draw_through_other", sub_000E7970, draw_glue_model_draw_through_other, RET_VOID, draw_writes_decline },
    { 0x000E0C00u, "picture_finished", sub_000E0C00, draw_glue_picture_finished, RET_VOID, draw_writes_decline },
    { 0x000E9650u, "picture_draw", sub_000E9650, draw_glue_picture_draw, RET_VOID, draw_writes_decline },
    { 0x000E86F0u, "plants_draw", sub_000E86F0, draw_glue_plants_draw, RET_VOID, draw_writes_plants_draw },
    { 0x000ECA70u, "ground_draw", sub_000ECA70, draw_glue_ground_draw, RET_VOID, draw_writes_ground_draw },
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
    { 0x00035380u, "steering_take_stock", sub_00035380, classes_glue_steering_take_stock, RET_VOID, classes_writes_decline },
    { 0x000329F0u, "timed_state_update", sub_000329F0, classes_glue_timed_state_update, RET_VOID, classes_writes_decline },
    { 0x001363C0u, "construct_2380c0", sub_001363C0, classes_glue_construct_2380c0, RET_INT, classes_writes_construct_2380c0 },
    { 0x00094B20u, "inline_array24_insert", sub_00094B20, containers_glue_inline_array24_insert, RET_INT, containers_writes_inline_array24_insert },
    { 0x00136E70u, "compound_add_part", sub_00136E70, containers_glue_compound_add_part, RET_INT, containers_writes_compound_add_part },
    { 0x00094D40u, "inline_array24_set_named", sub_00094D40, containers_glue_inline_array24_set_named, RET_VOID, containers_writes_inline_array24_set_named },
    { 0x00094BA0u, "inline_array24_set_only", sub_00094BA0, containers_glue_inline_array24_set_only, RET_INT, containers_writes_inline_array24_set_only },
    { 0x000D6490u, "mat4_multiply_in_place", sub_000D6490, matrix_glue_multiply_in_place, RET_INT, matrix_writes_mat4_this },
    { 0x00107E80u, "helper_value", sub_00107E80, objects_glue_helper_value, RET_INT, objects_writes_helper_value },
    { 0x0007D600u, "inline_array56_insert", sub_0007D600, containers_glue_inline_array56_insert, RET_INT, containers_writes_inline_array56_insert },
    { 0x00134620u, "inline_array56_append", sub_00134620, containers_glue_inline_array56_append, RET_INT, containers_writes_inline_array56_append },
    { 0x000AA590u, "format_take_over", sub_000AA590, vertex_glue_format_take_over, RET_INT, vertex_writes_format_take_over },
    { 0x000AA7B0u, "drawable_step", sub_000AA7B0, vertex_glue_drawable_step, RET_VOID, vertex_writes_drawable_step },
    { 0x000AA610u, "construct_22ae78", sub_000AA610, vertex_glue_construct_22ae78, RET_INT, vertex_writes_construct_22ae78 },
    { 0x000A9D80u, "object_22ae78_set_fixed", sub_000A9D80, vertex_glue_object_22ae78_set_fixed, RET_INT, vertex_writes_object_22ae78_set_fixed },
    { 0x000E2850u, "part_of_kind", sub_000E2850, objects_glue_part_of_kind, RET_INT, objects_writes_none },
    { 0x0011D100u, "chain_release_to_pool", sub_0011D100, lists_glue_chain_release_to_pool, RET_INT, lists_writes_chain_release_to_pool },
    { 0x000D6BC0u, "oriented_box_corners", sub_000D6BC0, geometry_glue_oriented_box_corners, RET_INT, geometry_writes_oriented_box_corners },
    { 0x00108670u, "model_second_box_bounds", sub_00108670, geometry_glue_model_second_box_bounds, RET_VOID, geometry_writes_model_box_bounds },
    { 0x001087A0u, "model_first_box_bounds", sub_001087A0, geometry_glue_model_first_box_bounds, RET_VOID, geometry_writes_model_box_bounds },
    { 0x000BB700u, "field_0xc0", sub_000BB700, small_glue_field_0xc0, RET_INT, small_writes_none },
    { 0x000D0A90u, "object_manager", sub_000D0A90, objects_glue_object_manager, RET_INT, objects_writes_none },
    { 0x000E19B0u, "zero_1arg", sub_000E19B0, small_glue_zero_1arg, RET_INT, small_writes_none },
    { 0x000C6FD0u, "init_c36d0_returning_self", sub_000C6FD0, classes_glue_init_c36d0_returning_self, RET_INT, leaves_writes_ecx_18 },
    { 0x00185290u, "init_with_transform", sub_00185290, classes_glue_init_with_transform, RET_INT, classes_writes_init_with_transform },
    { 0x000E4F90u, "named_record_construct", sub_000E4F90, classes_glue_named_record_construct, RET_INT, classes_writes_named_record_construct },
    { 0x000F58D0u, "angle_parameters_construct", sub_000F58D0, classes_glue_angle_parameters_construct, RET_INT, classes_writes_angle_parameters_construct },
    { 0x000E5010u, "ten_value_parameters_construct", sub_000E5010, classes_glue_ten_value_parameters_construct, RET_INT, classes_writes_ten_value_parameters_construct },
    { 0x0008ADC0u, "keyed_entry12_lookup_second", sub_0008ADC0, arrays_glue_keyed_entry12_lookup_second, RET_INT, arrays_writes_keyed_entry12_lookup },
    { 0x0007B180u, "named_pair_lookup", sub_0007B180, arrays_glue_named_pair_lookup, RET_INT, arrays_writes_named_pair_lookup },
    { 0x000F8DE0u, "inline_dword_array_append", sub_000F8DE0, containers_glue_inline_dword_array_append, RET_INT, containers_writes_inline_dword_array_append },
    { 0x0001AAD0u, "random_pick_for_key", sub_0001AAD0, arrays_glue_random_pick_for_key, RET_INT, arrays_writes_random_pick_for_key },
    { 0x000CB260u, "take_value_from_source", sub_000CB260, objects_glue_take_value_from_source, RET_AL, objects_writes_take_value_from_source },
    { 0x000BA090u, "oriented_object_construct", sub_000BA090, matrix_glue_oriented_object_construct, RET_INT, matrix_writes_oriented_object_construct },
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
    { 0x000923C0u, "element12_make_room", sub_000923C0, containers_glue_element12_make_room, RET_INT, containers_writes_element12_make_room },
    { 0x000E01D0u, "true_2args", sub_000E01D0, small_glue_true_2args, RET_AL, small_writes_none },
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
    { 0x0010DCC0u, "format_set_one", sub_0010DCC0, vertex_glue_format_set_one, RET_INT, vertex_writes_format_set_one },
    { 0x000E6340u, "handle_object_span", sub_000E6340, handles_glue_handle_object_span, RET_INT, handles_writes_handle_object_span },
    { 0x000C83B0u, "solid_properties_block_reset", sub_000C83B0, matrix_glue_solid_properties_block_reset, RET_INT, matrix_writes_solid_properties_block_reset },
    { 0x001139E0u, "counted_table_erase", sub_001139E0, hash_glue_counted_table_erase, RET_INT, hash_writes_counted_table_erase },
    { 0x0011CC90u, "table_key_pair_erase", sub_0011CC90, hash_glue_table_key_pair_erase, RET_INT, hash_writes_table_key_pair_erase },
    { 0x000E2680u, "link_tree_fix", sub_000E2680, lists_glue_link_tree_fix, RET_INT, lists_writes_link_tree_fix },
    { 0x00021E10u, "node_group_set_flag20", sub_00021E10, objects_glue_node_group_set_flag20, RET_INT, objects_writes_node_group_set_flag20 },
    { 0x00115D00u, "hash_value_full_probe", sub_00115D00, hash_glue_value_full_probe, RET_INT, hash_writes_none },
    { 0x000810F0u, "sorted_map_find", sub_000810F0, arrays_glue_sorted_map_find, RET_INT, arrays_writes_sorted_map_find },
    { 0x000F9300u, "pair_set_add_subtree", sub_000F9300, containers_glue_pair_set_add_subtree, RET_VOID, containers_writes_pair_set_add_subtree },
    { 0x0012AD10u, "node_first_attribute", sub_0012AD10, containers_glue_node_first_attribute, RET_INT, small_writes_none },
    { 0x00129A90u, "node_id_remove", sub_00129A90, containers_glue_node_id_remove, RET_INT, containers_writes_node_id_remove },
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
    { 0x000E7C90u, "indexed_entries_allocate", sub_000E7C90, arrays_glue_indexed_entries_allocate, RET_INT, arrays_writes_indexed_entries_allocate },
    { 0x00123CC0u, "object_123cc0_init", sub_00123CC0, classes_glue_object_123cc0_init, RET_INT, classes_writes_object_123cc0_init },
    { 0x0012A9E0u, "target_field_0c", sub_0012A9E0, small_glue_target_field_0c, RET_INT, small_writes_none },
    { 0x00038750u, "dword_array_clear", sub_00038750, arrays_glue_dword_array_clear, RET_INT, arrays_writes_dword_array_clear },
    { 0x001210B0u, "init_1210b0", sub_001210B0, classes_glue_init_1210b0, RET_INT, classes_writes_init_1210b0 },
    { 0x000BA020u, "word_0a_signed", sub_000BA020, small_glue_word_0a_signed, RET_INT, small_writes_none },
    { 0x000BA010u, "word_0a_unsigned", sub_000BA010, small_glue_word_0a_unsigned, RET_INT, small_writes_none },
    { 0x0011BA70u, "target_field_04", sub_0011BA70, small_glue_target_field_04, RET_INT, small_writes_none },
    { 0x000E0110u, "record_0110_init", sub_000E0110, classes_glue_record_0110_init, RET_INT, classes_writes_record_0110_init },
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
    { 0x000DA910u, "object_signal_event", sub_000DA910, objects_glue_object_signal_event, RET_INT, objects_writes_object_signal_event },
    { 0x000980E0u, "tagged_message_dispatch", sub_000980E0, containers_glue_tagged_message_dispatch, RET_INT, containers_writes_tagged_message_dispatch },
    { 0x00092EC0u, "camera_array_update", sub_00092EC0, geometry_glue_camera_array_update, RET_INT, geometry_writes_camera_array_update },
    { 0x0009B740u, "camera_ring_update", sub_0009B740, geometry_glue_camera_ring_update, RET_INT, geometry_writes_camera_ring_update },
    { 0x000D7490u, "matrix_block_build60", sub_000D7490, matrix_glue_block60_build, RET_INT, matrix_writes_block60_build },
    { 0x000C22F0u, "base_vtable_set", sub_000C22F0, classes_glue_base_vtable_set, RET_INT, classes_writes_base_vtable_set },
    { 0x001345F0u, "inline_array56_clear", sub_001345F0, containers_glue_inline_array56_clear, RET_INT, containers_writes_inline_array56_clear },
    { 0x00164070u, "construct_child_of_parent", sub_00164070, classes_glue_construct_child_of_parent, RET_INT, classes_writes_construct_child_of_parent },
    { 0x000D2350u, "volume_millibels", sub_000D2350, sounds_glue_volume_millibels, RET_ST0, sounds_writes_volume_millibels },
    { 0x000D2D50u, "streamed_sound_goes_on", sub_000D2D50, sounds_glue_streamed_sound_goes_on, RET_AL, sounds_writes_decline },
    { 0x00062E30u, "follow_focus", sub_00062E30, lists_glue_follow_focus, RET_VOID, lists_writes_follow_focus },
    { 0x000F8040u, "spheres_touching_region", sub_000F8040, geometry_glue_spheres_touching_region, RET_VOID, geometry_writes_spheres_touching_region },
    { 0x00086540u, "tint_parts_from_element", sub_00086540, objects_glue_tint_parts_from_element, RET_VOID, objects_writes_tint_parts_from_element },
    { 0x00172430u, "plane_set_rebuild", sub_00172430, matrix_glue_plane_set_rebuild, RET_VOID, matrix_writes_plane_set_rebuild },
    { 0x00171160u, "search_hull_construct", sub_00171160, matrix_glue_search_hull_construct, RET_INT, matrix_writes_search_hull_construct },
    { 0x0007E490u, "part_plus_owner_sum", sub_0007E490, small_glue_part_plus_owner_sum, RET_ST0, small_writes_none },
    { 0x000E1730u, "copy_scaling_3x3", sub_000E1730, matrix_glue_copy_scaling_3x3, RET_INT, matrix_writes_copy_scaling_3x3 },
    { 0x00060260u, "field_0x128", sub_00060260, small_glue_field_0x128, RET_INT, small_writes_none },
    { 0x0003C650u, "forward_to_empty_method", sub_0003C650, small_glue_forward_to_empty_method, RET_INT, small_writes_none },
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
    { 0x00076DB0u, "sub_object_70_address", sub_00076DB0, small_glue_sub_object_70_address, RET_INT, small_writes_none },
    { 0x000FD1D0u, "table_owner_b0_get_value", sub_000FD1D0, hash_glue_table_owner_b0_get_value, RET_INT, small_writes_none },
    { 0x000D7040u, "sphere_touches_oriented_box", sub_000D7040, geometry_glue_sphere_touches_oriented_box, RET_AL, small_writes_none },
    { 0x0004F540u, "always_false", sub_0004F540, small_glue_always_false, RET_INT, small_writes_none },
    { 0x000508A0u, "byte_c4", sub_000508A0, small_glue_byte_c4, RET_INT, small_writes_none },
    { 0x000508F0u, "linked_flag_bit9_when_run_out", sub_000508F0, small_glue_linked_flag_bit9_when_run_out, RET_INT, small_writes_none },
    { 0x00029A00u, "field_0x04_word", sub_00029A00, small_glue_field_0x04_word, RET_INT, small_writes_none },
    { 0x000122C0u, "owner_of_sub_bc", sub_000122C0, small_glue_owner_of_sub_bc, RET_INT, small_writes_none },
    { 0x0011AB50u, "object_group_place", sub_0011AB50, objects_glue_object_group_place, RET_INT, objects_writes_object_group_place },
    { 0x000F4700u, "spread_diagonals", sub_000F4700, geometry_glue_spread_diagonals, RET_INT, geometry_writes_spread_diagonals },
    { 0x000F4880u, "ripple_height", sub_000F4880, geometry_glue_ripple_height, RET_ST0, geometry_writes_ripple_height },
    { 0x000F4380u, "ripple_update", sub_000F4380, geometry_glue_ripple_update, RET_VOID, geometry_writes_ripple_update },
    { 0x000AD970u, "stalk_push_from", sub_000AD970, geometry_glue_stalk_push_from, RET_VOID, geometry_writes_stalk_push_from },
    { 0x000ADEF0u, "stalks_push_from", sub_000ADEF0, geometry_glue_stalks_push_from, RET_INT, geometry_writes_stalks_push_from },
    { 0x000ABA40u, "insect_update", sub_000ABA40, geometry_glue_insect_update, RET_VOID, geometry_writes_insect_update },
    { 0x000ADA70u, "stalk_step", sub_000ADA70, geometry_glue_stalk_step, RET_VOID, geometry_writes_stalk_step },
    { 0x0010BCB0u, "search_table_find", sub_0010BCB0, containers_glue_search_table_find, RET_INT, containers_writes_arg0_word },
    { 0x000740F0u, "state_range_find", sub_000740F0, containers_glue_state_range_find, RET_INT, small_writes_none },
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
    { 0x000FFA70u, "record_mark_unlisted_slots", sub_000FFA70, records_glue_record_mark_unlisted_slots, RET_INT, records_writes_record_mark_unlisted_slots },
    { 0x0008A7D0u, "sorted_key_lower_bound", sub_0008A7D0, containers_glue_sorted_key_lower_bound, RET_INT, containers_writes_sorted_key_lower_bound },
    { 0x00115D50u, "record_acquire_a", sub_00115D50, hash_glue_record_acquire_a, RET_INT, hash_writes_record_acquire_a },
    { 0x00115DB0u, "record_acquire_b", sub_00115DB0, hash_glue_record_acquire_b, RET_INT, hash_writes_record_acquire_b },
    { 0x00063E60u, "keyed_object_is_gone", sub_00063E60, hash_glue_keyed_object_is_gone, RET_AL, hash_writes_keyed_object_is_gone },
    { 0x00074000u, "live_object_by_key", sub_00074000, hash_glue_live_object_by_key, RET_INT, hash_writes_none },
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
    { 0x000C7BE0u, "construct_23291c", sub_000C7BE0, classes_glue_construct_23291c, RET_INT, classes_writes_construct_23291c },
    { 0x00102FE0u, "interval_squeeze", sub_00102FE0, objects_glue_interval_squeeze, RET_INT, objects_writes_interval_squeeze },
    { 0x000E4D50u, "object_set_z_axis", sub_000E4D50, matrix_glue_object_set_z_axis, RET_INT, matrix_writes_object_set_z_axis },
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
    { 0x0006DCB0u, "holder_set_property", sub_0006DCB0, objects_glue_holder_set_property, RET_INT, objects_writes_holder_set_property },
    { 0x00111540u, "variant_set_pick", sub_00111540, objects_glue_variant_set_pick, RET_INT, objects_writes_variant_set_pick },
    { 0x000D5410u, "format_into", sub_000D5410, memstr_glue_format_into, RET_INT, memstr_writes_format_into },
    { 0x000D5EF0u, "quat_from_euler", sub_000D5EF0, vecmath_glue_quat_from_euler, RET_INT, vecmath_writes_quat_from_euler },
    { 0x00111870u, "facing_rotation", sub_00111870, vecmath_glue_facing_rotation, RET_VOID, vecmath_writes_facing_rotation },
    { 0x000D3D20u, "sound_slot_in_range", sub_000D3D20, vecmath_glue_sound_slot_in_range, RET_AL, vecmath_writes_none },
    { 0x0009D620u, "tilted_look_direction", sub_0009D620, vecmath_glue_tilted_look_direction, RET_INT, vecmath_writes_tilted_look_direction },
    { 0x00107D50u, "kind_has_entry", sub_00107D50, animation_glue_kind_has_entry, RET_AL, small_writes_none },
    { 0x0010F680u, "driven_track_set_position", sub_0010F680, animation_glue_driven_track_set_position, RET_INT, animation_writes_driven_track_set_position },
    { 0x000221A0u, "live_target_ref", sub_000221A0, hash_glue_live_target_ref, RET_INT, hash_writes_none },
    { 0x001047C0u, "handle_place_object", sub_001047C0, objects_glue_handle_place_object, RET_INT, objects_writes_handle_place_object },
    { 0x00109820u, "object_life_tick", sub_00109820, objects_glue_object_life_tick, RET_VOID, objects_writes_object_life_tick },
    { 0x0010BFB0u, "attached_items_place", sub_0010BFB0, objects_glue_attached_items_place, RET_VOID, objects_writes_attached_items_place },
    { 0x0010C320u, "attached_lists_place", sub_0010C320, objects_glue_attached_lists_place, RET_VOID, objects_writes_attached_lists_place },
    { 0x000D03C0u, "object_pool_construct", sub_000D03C0, objects_glue_object_pool_construct, RET_INT, objects_writes_object_pool_construct },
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
    { 0x00037230u, "dword_clear_indirect", sub_00037230, small_glue_dword_clear_indirect, RET_VOID, small_writes_ecx_4 },
    { 0x0006ACF0u, "global_2487a8_flag_set", sub_0006ACF0, small_glue_global_2487a8_flag_set, RET_VOID, small_writes_global_2487a8_flag },
    { 0x0006AD00u, "global_2487a8_flag_clear", sub_0006AD00, small_glue_global_2487a8_flag_clear, RET_VOID, small_writes_global_2487a8_flag },
    { 0x001226E0u, "global_2867f4_bit1_set", sub_001226E0, small_glue_global_2867f4_bit1_set, RET_VOID, small_writes_global_2867f4 },
    { 0x001226F0u, "global_2867f4_bit1_clear", sub_001226F0, small_glue_global_2867f4_bit1_clear, RET_VOID, small_writes_global_2867f4 },
    { 0x001AA1C0u, "dword_copy_to_14", sub_001AA1C0, small_glue_dword_copy_to_14, RET_INT, leaves_writes_ecx_14_4 },
    { 0x001A9880u, "count_leading_sentinels", sub_001A9880, small_glue_count_leading_sentinels, RET_INT, leaves_writes_none },
    { 0x0007B9C0u, "flagged_tree_notify", sub_0007B9C0, objects_glue_flagged_tree_notify, RET_VOID, objects_writes_flagged_tree_notify },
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
    { 0x0011D560u, "sorted_dword_insert", sub_0011D560, arrays_glue_sorted_dword_insert, RET_INT, arrays_writes_sorted_dword_insert },
    { 0x0010E720u, "dword_vector_insert", sub_0010E720, arrays_glue_dword_vector_insert, RET_INT, arrays_writes_dword_vector_insert },
    { 0x000CEEE0u, "scale_lookup", sub_000CEEE0, arrays_glue_scale_lookup, RET_ST0, arrays_writes_scale_lookup },
    { 0x00089980u, "retire_global_block", sub_00089980, small_glue_retire_global_block, RET_INT, small_writes_retire_global_block },
    { 0x0005FF10u, "refresh_selection", sub_0005FF10, objects_glue_refresh_selection, RET_INT, objects_writes_refresh_selection },
    { 0x0009E0D0u, "records_drop_between", sub_0009E0D0, arrays_glue_records_drop_between, RET_INT, arrays_writes_records_drop_between },
    { 0x0008AEF0u, "record72_insert", sub_0008AEF0, arrays_glue_record72_insert, RET_INT, arrays_writes_record72_insert },
    { 0x001A72F0u, "vec3_minmax_accum", sub_001A72F0, geometry_glue_vec3_minmax_accum, RET_INT, geometry_writes_vec3_minmax },
    { 0x0010EF50u, "spherical_to_vec3", sub_0010EF50, vecmath_glue_spherical_to_vec3, RET_VOID, vecmath_writes_spherical_to_vec3 },
    { 0x0010EFB0u, "step_towards", sub_0010EFB0, vecmath_glue_step_towards, RET_ST0, vecmath_writes_none },
    { 0x00168690u, "vec4_replace_below", sub_00168690, vecmath_glue_vec4_replace_below, RET_INT, vecmath_writes_vec4_replace_below },
    { 0x001078C0u, "object_record_for_key", sub_001078C0, animation_glue_object_record_for_key, RET_INT, small_writes_none },
    { 0x00107A90u, "object_composed_matrix", sub_00107A90, matrix_glue_object_composed_matrix, RET_INT, matrix_writes_object_composed_matrix },
    { 0x0010EE10u, "angle_turn_between", sub_0010EE10, vecmath_glue_angle_turn_between, RET_ST0, vecmath_writes_angle_turn_between },
    { 0x000D55D0u, "quat_from_axis_angle", sub_000D55D0, vecmath_glue_quat_from_axis_angle, RET_VOID, vecmath_writes_quat_from_axis_angle },
    { 0x000D54E0u, "quat_between_directions", sub_000D54E0, vecmath_glue_quat_between_directions, RET_INT, vecmath_writes_quat_between_directions },
    { 0x000D6370u, "matrix_along_direction", sub_000D6370, vecmath_glue_matrix_along_direction, RET_INT, vecmath_writes_ecx_mat4 },
    { 0x000F2850u, "placed_node_update_world", sub_000F2850, matrix_glue_placed_node_update_world, RET_VOID, matrix_writes_placed_node_update_world },
    { 0x000CFC00u, "active_slot_claim", sub_000CFC00, objects_glue_active_slot_claim, RET_INT, objects_writes_active_slot_claim },
    { 0x000D02F0u, "delayed_sound_step", sub_000D02F0, objects_glue_delayed_sound_step, RET_VOID, objects_writes_delayed_sound_step },
    { 0x000D3AA0u, "delayed_request_update", sub_000D3AA0, objects_glue_delayed_request_update, RET_VOID, objects_writes_delayed_request_update },
    { 0x000D2280u, "slot_handover_update", sub_000D2280, objects_glue_slot_handover_update, RET_VOID, objects_writes_slot_handover_update },
    { 0x000D0A60u, "sounds_step", sub_000D0A60, objects_glue_sounds_step, RET_VOID, objects_writes_decline },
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
    { 0x0010F880u, "look_sets_sample", sub_0010F880, vecmath_glue_look_sets_sample, RET_VOID, vecmath_writes_look_sets_sample },
    { 0x001147E0u, "track_player_advance", sub_001147E0, vecmath_glue_track_player_advance, RET_AL, vecmath_writes_track_player_advance },
    { 0x0017BD70u, "sincos_table_fill", sub_0017BD70, vecmath_glue_sincos_table_fill, RET_INT, vecmath_writes_sincos_table_fill },
    { 0x00092B20u, "orient_ring3_update", sub_00092B20, vecmath_glue_orient_ring3_update, RET_INT, vecmath_writes_orient_ring3_update },
    { 0x00034140u, "orient_tween_update", sub_00034140, geometry_glue_orient_tween_update, RET_VOID, geometry_writes_orient_tween_update },
    { 0x0003B270u, "swing_parts_update", sub_0003B270, geometry_glue_swing_parts_update, RET_VOID, geometry_writes_swing_parts_update },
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
    { 0x00113EE0u, "reset_init_block", sub_00113EE0, small_glue_reset_init_block, RET_INT, small_writes_reset_init_block },
    { 0x000C6EB0u, "construct_params", sub_000C6EB0, small_glue_construct_params, RET_INT, small_writes_construct_params },
    { 0x000FF280u, "construct_record_248", sub_000FF280, records_glue_construct_record_248, RET_INT, records_writes_construct_record_248 },
    { 0x000FF390u, "construct_record_248_set", sub_000FF390, records_glue_construct_record_248_set, RET_INT, records_writes_construct_record_248_set },
    { 0x000FEF30u, "retire_record_node", sub_000FEF30, records_glue_retire_record_node, RET_VOID, records_writes_retire_record_node },
    { 0x0011D650u, "pool_take_clear", sub_0011D650, lists_glue_pool_take_clear, RET_INT, lists_writes_pool_take_clear },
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
    { 0x000E47D0u, "owned_vector_erase", sub_000E47D0, arrays_glue_owned_vector_erase, RET_VOID, lod_writes_decline },
    { 0x000E4850u, "doomed_destroy", sub_000E4850, arrays_glue_doomed_destroy, RET_VOID, lod_writes_decline },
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
    { 0x0005CA70u, "erase_range_28", sub_0005CA70, arrays_glue_erase_range_28, RET_VOID, arrays_writes_erase_range_28 },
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
    { 0x000D9A30u, "construct_callstack_object", sub_000D9A30, classes_glue_construct_callstack_object, RET_INT, classes_writes_construct_callstack_object },
    { 0x000D7540u, "error_object_construct", sub_000D7540, classes_glue_error_object_construct, RET_INT, classes_writes_error_object_construct },
    { 0x000DA9A0u, "copy_colon_or_prefixed", sub_000DA9A0, memstr_glue_copy_colon_or_prefixed, RET_INT, memstr_writes_copy_colon_or_prefixed },
    { 0x000B0B50u, "construct_vec3_pair", sub_000B0B50, classes_glue_construct_vec3_pair, RET_INT, classes_writes_construct_vec3_pair },
    { 0x0010E790u, "map_insert_if_absent", sub_0010E790, arrays_glue_map_insert_if_absent, RET_INT, arrays_writes_map_insert_if_absent },
    { 0x000954D0u, "find_resource_c1927c00", sub_000954D0, resources_glue_find_c1927c00, RET_INT, resources_writes_none },
    { 0x000D1870u, "find_resource_1520e7af", sub_000D1870, resources_glue_find_1520e7af, RET_INT, resources_writes_none },
    { 0x00110570u, "id_table_lookup", sub_00110570, resources_glue_id_table_lookup, RET_INT, resources_writes_none },
    { 0x000AF860u, "numbered_resource_next", sub_000AF860, resources_glue_numbered_resource_next, RET_INT, resources_writes_numbered_resource_next },
    { 0x000DE840u, "resource_touch", sub_000DE840, resources_glue_touch, RET_INT, resources_writes_decline },
    { 0x000DB1A0u, "resource_data_for", sub_000DB1A0, resources_glue_data_for, RET_INT, resources_writes_decline },
    { 0x000DCDE0u, "file_read_ended", sub_000DCDE0, resources_glue_file_read_ended, RET_VOID, resources_writes_decline },
    { 0x0019FDD0u, "resource_touch_current", sub_0019FDD0, resources_glue_touch_current, RET_VOID, resources_writes_touch_current },
    { 0x000B9CB0u, "shared_string_free", sub_000B9CB0, memory_glue_shared_string_free, RET_INT, memory_writes_shared_string_free },
    { 0x000B9C70u, "string_duplicate", sub_000B9C70, memory_glue_string_duplicate, RET_INT, memory_writes_string_duplicate },
    { 0x000BCA80u, "scratch_array_construct", sub_000BCA80, memory_glue_scratch_array_construct, RET_INT, memory_writes_scratch_array_construct },
    { 0x000BCB10u, "scratch_array_destroy", sub_000BCB10, memory_glue_scratch_array_destroy, RET_VOID, memory_writes_scratch_array_destroy },
    { 0x000C49E0u, "scratch48_array_construct", sub_000C49E0, memory_glue_scratch48_array_construct, RET_INT, memory_writes_scratch48_array_construct },
    { 0x000C4A80u, "scratch48_array_destroy", sub_000C4A80, memory_glue_scratch48_array_destroy, RET_VOID, memory_writes_scratch48_array_destroy },
    { 0x001298F0u, "hit_collector_destroy", sub_001298F0, memory_glue_hit_collector_destroy, RET_VOID, memory_writes_hit_collector_destroy },
    { 0x000BCE10u, "collector_take_pair", sub_000BCE10, memory_glue_collector_take_pair, RET_VOID, memory_writes_collector_take_pair },
    { 0x000BCFC0u, "pair_collector_destroy", sub_000BCFC0, memory_glue_pair_collector_destroy, RET_VOID, memory_writes_pair_collector_destroy },
    { 0x0010D950u, "vertex_data_release", sub_0010D950, memory_glue_vertex_data_release, RET_INT, memory_writes_vertex_data_release },
    { 0x00186FE0u, "named_object_destroy", sub_00186FE0, memory_glue_named_object_destroy, RET_VOID, memory_writes_named_object_destroy },
    { 0x00181500u, "manager_release", sub_00181500, memory_glue_manager_release, RET_INT, memory_writes_manager_release },
    { 0x00181540u, "manager_release_sized", sub_00181540, memory_glue_manager_release_sized, RET_INT, memory_writes_manager_release },
    { 0x0004EC10u, "vertex_base_delete", sub_0004EC10, memory_glue_vertex_base_delete, RET_INT, memory_writes_vertex_base_delete },
    { 0x0004ED20u, "vertex_object_destroy", sub_0004ED20, memory_glue_vertex_object_destroy, RET_INT, memory_writes_vertex_object_destroy },
    { 0x000666E0u, "vertex_object_delete", sub_000666E0, memory_glue_vertex_object_delete, RET_INT, memory_writes_vertex_object_delete },
    { 0x000F2990u, "block_pair_free", sub_000F2990, memory_glue_block_pair_free, RET_INT, memory_writes_block_pair_free },
    { 0x00095C60u, "owned_blocks_erase", sub_00095C60, memory_glue_owned_blocks_erase, RET_VOID, memory_writes_owned_blocks_erase },
    { 0x000E6B90u, "resource_parts_unload", sub_000E6B90, memory_glue_resource_parts_unload, RET_VOID, memory_writes_resource_parts_unload },
    { 0x000E6D90u, "resource_unload", sub_000E6D90, memory_glue_resource_unload, RET_VOID, memory_writes_resource_unload },
    { 0x0006FCB0u, "class_22b894_delete", sub_0006FCB0, memory_glue_class_22b894_delete, RET_INT, memory_writes_vtable_only_delete },
    { 0x000D9A70u, "class_23389c_delete", sub_000D9A70, memory_glue_class_23389c_delete, RET_INT, memory_writes_class_23389c_delete },
    { 0x000DE820u, "six_lists_delete", sub_000DE820, memory_glue_six_lists_delete, RET_INT, memory_writes_six_lists_delete },
    { 0x00181580u, "class_23d78c_delete", sub_00181580, memory_glue_class_23d78c_delete, RET_INT, memory_writes_vtable_only_delete },
    { 0x00070D80u, "class_22bb38_delete", sub_00070D80, memory_glue_class_22bb38_delete, RET_INT, memory_writes_class_22bb38_delete },
    { 0x000D2860u, "class_233428_delete", sub_000D2860, memory_glue_class_233428_delete, RET_INT, memory_writes_class_233428_delete },
    { 0x001A2C80u, "class_2400a4_delete", sub_001A2C80, memory_glue_class_2400a4_delete, RET_INT, memory_writes_vtable_only_delete },
    { 0x00079D40u, "dword_array_destroy", sub_00079D40, memory_glue_dword_array_destroy, RET_INT, memory_writes_array_destroy },
    { 0x000373A0u, "owned_dword_array_destroy", sub_000373A0, memory_glue_owned_dword_array_destroy, RET_INT, memory_writes_owned_dword_array_destroy },
    { 0x001A0000u, "class_23ffa0_destroy", sub_001A0000, memory_glue_class_23ffa0_destroy, RET_INT, memory_writes_class_23ffa0_destroy },
    { 0x0003A5B0u, "class_228a70_destroy", sub_0003A5B0, memory_glue_class_228a70_destroy, RET_INT, memory_writes_class_228a70_destroy },
    { 0x000CC390u, "three_arrays_destroy", sub_000CC390, memory_glue_three_arrays_destroy, RET_INT, memory_writes_three_arrays_destroy },
    { 0x000CC0D0u, "three_arrays_construct", sub_000CC0D0, memory_glue_three_arrays_construct, RET_INT, memory_writes_three_arrays_construct },
    { 0x00095250u, "dword3_array_destroy", sub_00095250, memory_glue_dword3_array_destroy, RET_INT, memory_writes_array_destroy },
    { 0x000BA420u, "body_saved_motion", sub_000BA420, small_glue_body_saved_motion, RET_INT, small_writes_none },
    { 0x0012C610u, "wrapped_body_is_fixed", sub_0012C610, small_glue_wrapped_body_is_fixed, RET_INT, small_writes_none },
    { 0x001250C0u, "body_pair_push", sub_001250C0, small_glue_body_pair_push, RET_VOID, small_writes_decline },
    { 0x00124F40u, "body_pair_set_in_world", sub_00124F40, small_glue_body_pair_set_in_world, RET_INT, small_writes_decline },
    { 0x00124AE0u, "body_pair_set_owner_and_layer", sub_00124AE0, small_glue_body_pair_set_owner_and_layer, RET_INT, small_writes_decline },
    { 0x00124910u, "body_pair_set_free", sub_00124910, small_glue_body_pair_set_free, RET_INT, small_writes_decline },
    { 0x00124930u, "body_pair_is_free", sub_00124930, small_glue_body_pair_is_free, RET_INT, small_writes_none },
    { 0x001355F0u, "led_proxy_body_is_free", sub_001355F0, small_glue_led_proxy_body_is_free, RET_INT, small_writes_none },
    { 0x0012AB50u, "body_set_collision_group", sub_0012AB50, small_glue_body_set_collision_group, RET_VOID, small_writes_decline },
    { 0x0012AB10u, "body_set_layer", sub_0012AB10, small_glue_body_set_layer, RET_INT, small_writes_decline },
    { 0x00132530u, "body_create_with_own_shape", sub_00132530, small_glue_body_create_with_own_shape, RET_INT, small_writes_decline },
    { 0x000B9250u, "class_count_members", sub_000B9250, small_glue_class_count_members, RET_INT, small_writes_none },
    { 0x000B9210u, "class_member_at", sub_000B9210, small_glue_class_member_at, RET_INT, small_writes_none },
    { 0x001198C0u, "base_take_message", sub_001198C0, small_glue_base_take_message, RET_VOID, small_writes_decline },
    { 0x0012C5F0u, "wrapped_body_is_keyframed", sub_0012C5F0, small_glue_wrapped_body_is_keyframed, RET_INT, small_writes_none },
    { 0x000112F0u, "behaviour_value", sub_000112F0, abilities_glue_behaviour_value, RET_INT, abilities_writes_none },
    { 0x0010DFE0u, "attachments_set_shown", sub_0010DFE0, attach_glue_attachments_set_shown, RET_VOID, attach_writes_attachments_set_shown },
    { 0x00109710u, "prop_set_shown", sub_00109710, attach_glue_prop_set_shown, RET_VOID, attach_writes_prop_set_shown },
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
static unsigned char s_break[2048];  /* >= TRAMP_POOL */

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
#define TRAMP_POOL 2048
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
