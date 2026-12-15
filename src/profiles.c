/* SPDX-License-Identifier: MIT
 * Per-build profile table and pure verification helpers.
 *
 * Native clip/event ABI derived from zsoltf/mpc-3-ce (MIT) and verified
 * against Gen 1 (armhf) and Gen 2 (aarch64) MPC OS 3.10.1.12 binaries.
 */
#include "profiles.h"

#include <string.h>

static const CbProfile CB_PROFILES[] = {
    /* ----------------------------------------------------------------------
     * Gen 1 MPC OS 3.10.1.12 (/usr/bin/MPC, ELF32 ARM hard-float PIE)
     * Verified live on Gen 1 MPC One.
     * ---------------------------------------------------------------------- */
    {
        .name       = "gen1-3.10.1.12",
        .fw_version = "3.10.1.12",
        .arch       = CB_ARCH_ARM32,
        .build_id   = {
            0x85, 0x1d, 0x05, 0x0e, 0xb0, 0x3c, 0xe0, 0xb8, 0x66, 0x3a,
            0xaa, 0x57, 0x2b, 0x25, 0x99, 0x81, 0x3c, 0xbf, 0x53, 0xd4
        },

        .hook_len = 8u,
        .hook_rva = {
            0x01030d20u, /* MpcClipLanes::MpcClipLanes entry (r0 = lanes, r1 = root) */
            0x01032f70u, /* MpcClipLanes::~MpcClipLanes +4   (r0 = lanes) */
            0x02d6d0c4u  /* PerThreadQueues::dispatch entry  (r0 = queues + 4) */
        },
        .hook_expected = {
            /* strd r4,r5,[sp,#-36]!; mov r5,r2 */
            { 0xf4, 0x42, 0x6d, 0xe1, 0x02, 0x50, 0xa0, 0xe1 },
            /* strd r4,r5,[sp,#-24]!; strd r6,r7,[sp,#8] */
            { 0xf8, 0x41, 0x6d, 0xe1, 0xf8, 0x60, 0xcd, 0xe1 },
            /* strd r4,r5,[sp,#-16]!; mov r5,r0 */
            { 0xf0, 0x41, 0x6d, 0xe1, 0x00, 0x50, 0xa0, 0xe1 }
        },

        .rva_lanes_vptr             = 0x06dec620u,
        .rva_clip_vptr              = 0x06e9b394u,
        .rva_track_vptr             = 0x06ea28c8u,
        .rva_sequence_vptr          = 0x06ea1f68u,
        .rva_project_vptr           = 0x06ea1468u,
        .rva_event_owner_vptr       = 0x06df0c18u,
        .rva_per_thread_queues_vptr = 0x06e08ed8u,
        .rva_thread_queues_vptr     = 0x06e08eecu,

        .rva_drumprogram_vptr       = 0x06e9e648u,
        .rva_audioprogram_vptr      = 0x06e9d8e4u,
        .rva_midiprogram_vptr       = 0x06e9fd70u,
        .rva_pluginprogram_vptr     = 0x06ea0488u,
        .rva_cvprogram_vptr         = 0x06e9e45cu,
        .rva_keygroupprogram_vptr   = 0x06e9eea0u,

        .off_root_project           = 0x26cu,
        .off_root_lanes             = 0x78cu,

        .off_lanes_columns          = 0x034u,
        .off_lanes_rows             = 0x048u,
        .off_lanes_root             = 0x178u,
        .off_lanes_command_factory  = 0x17cu,
        .off_lanes_command_manager  = 0x180u,
        .off_lanes_project          = 0x184u,
        .off_lanes_flag             = 0x1b8u,
        .off_lanes_track_vec        = 0x1bcu,
        .off_lanes_clip_pool        = 0x1c0u,

        .off_factory_queues         = 0x004u,
        .off_factory_project        = 0x014u,
        .off_queues_ui_subobj       = 0x004u,

        .off_project_cur_track      = 0x0a0u,
        .off_project_cur_sequence   = 0x0e4u,
        .off_project_sel_track      = 0x1b4u,
        .off_project_sel_row        = 0x1b8u,
        .off_project_sel_is_seq     = 0x1bcu,

        .off_clip_event_owner       = 0x3b8u,
        .off_event_owner_tree       = 0x030u,
        .off_event_owner_sentinel   = 0x034u,
        .off_event_owner_root       = 0x038u,
        .off_event_owner_left       = 0x03cu,
        .off_event_owner_right      = 0x040u,
        .off_event_owner_count      = 0x044u,
        .off_rb_node_payload        = 0x010u,

        .off_track_name             = 0x468u,
        .off_track_loop_mode        = 0x508u,
        .off_track_loop_len         = 0x510u,
        .off_track_loop_en          = 0x518u,
        .off_track_program          = 0x648u,
        .off_pluginprog_name        = 0x1c50u,
        .off_sequence_length        = 0x1a8u,

        .off_per_thread_depth       = 0x0f0u,

        .rva_clip_track             = 0x010255bcu,
        .rva_clip_lookup            = 0x01025ef0u,
        .rva_clip_state             = 0x01026e10u,
        .rva_clip_create            = 0x0102c3ecu,
        .rva_clip_extent            = 0x026faac4u,
        .rva_clip_set_length        = 0x01acec54u,
        .rva_track_set_length       = 0x01ad55bcu,
        .rva_shared_release         = 0x00cc5c34u,

        .rva_step_lower_bound       = 0x0270bd64u,
        .rva_step_note_ctor         = 0x02724d84u,
        .rva_step_set_insert        = 0x0117e6dcu,
        .rva_step_set_release       = 0x0206df74u,
        .rva_step_modified_release  = 0x0206dfdcu,
        .rva_step_command_factory   = 0x01ac7a64u,
        .rva_string_default         = 0x00954a18u,
        .rva_string_destroy         = 0x00940bc0u,

        .rva_sequencer_vptr         = 0x06e76e6cu,
        .rva_clip_players_vptr      = 0x06df9d14u,
        .off_lanes_sequencer        = 0x1a8u,
        .off_seq_playback           = 0x3ecu,
        .off_seq_clip_players       = 0x3f4u,
        .off_seq_transport          = 0x3fcu,
        .off_seq_clock              = 0x400u,
        .off_seq_timesig            = 0x2e8u,
        .off_seq_song               = 0x404u,
        .off_seq_master_tempo       = 0x1e8u,
        .off_seq_cur_sequence       = 0x22cu,
        .off_transport_state        = 0x258u,
        .off_song_active            = 0x10cu,
        .off_song_bpm               = 0x0e0u,
        .off_master_en              = 0x02cu,
        .off_master_bpm             = 0x058u,
        .off_sequence_bpm           = 0x08cu,
        .off_clock_tick             = 0x0a8u,
        .off_timesig_num            = 0x078u,
        .off_timesig_tpb            = 0x07cu,
        .off_playback_transport     = 0x078u,
        .off_transport_playing      = 0x114u,
        .rva_seq_get_now_tick       = 0x01ff99ccu,
        .rva_cp_get_clip_tick       = 0x01fdac3cu,
        .rva_cp_is_clip_playing     = 0x01fdaa18u,

        .off_track_color            = 0x618u,
        .off_clip_pool_scenes       = 0x060u,
        .scene_stride               = 136u,
        .off_scene_name             = 0x010u,
        .off_scene_color            = 0x024u,

        .rva_lanes_launch_clip      = 0x01026f8cu,
        .rva_lanes_launch_row       = 0x01025d78u,
        .rva_lanes_stop_track       = 0x01026190u,
        .rva_lanes_stop_all         = 0x010263c4u,

        .off_root_engine_mode       = 0x118u,
        .rva_engine_mode_vptr       = 0x06df29a4u,
        .off_engine_mode_current    = 0x040u,
        .rva_modal_mgr_ptr          = 0x07089228u,
        .rva_modal_mgr_vptr         = 0x06de54a4u,
        .off_modal_mgr_count        = 0x014u,

        .rva_seq_play               = 0x0200b86cu,
        .rva_seq_stop               = 0x0200954cu,
        .rva_playback_stop          = 0x02023858u
    },

    /* ----------------------------------------------------------------------
     * Gen 1 MPC OS 3.11.0.12 (/usr/bin/MPC, ELF32 ARM hard-float PIE)
     * Yocto scarthgap (glibc 2.39); armhf binary built <= glibc 2.31 works
     * on both 3.10.1.12 and 3.11.0.12.
     * Core clip read/write verified on Gen 1 MPC One; optional pos, meta,
     * launch, focus and transport coordinates mapped & verified offline.
     * ---------------------------------------------------------------------- */
    {
        .name       = "gen1-3.11.0.12",
        .fw_version = "3.11.0.12",
        .arch       = CB_ARCH_ARM32,
        .build_id   = {
            0xf1, 0xeb, 0xdd, 0xca, 0xf2, 0x95, 0xb4, 0x37, 0xd6, 0xdf,
            0xed, 0xb5, 0x78, 0x9e, 0x2c, 0x2f, 0x79, 0x0c, 0x40, 0xd5
        },

        .hook_len = 8u,
        .hook_rva = {
            0x01049150u, /* MpcClipLanes::MpcClipLanes entry (r0 = lanes, r1 = root) */
            0x0104b3a0u, /* MpcClipLanes::~MpcClipLanes +4   (r0 = lanes) */
            0x02e1209cu  /* PerThreadQueues::dispatch entry  (r0 = queues + 4) */
        },
        .hook_expected = {
            /* strd r4,r5,[sp,#-36]!; mov r5,r2 */
            { 0xf4, 0x42, 0x6d, 0xe1, 0x02, 0x50, 0xa0, 0xe1 },
            /* strd r4,r5,[sp,#-24]!; strd r6,r7,[sp,#8] */
            { 0xf8, 0x41, 0x6d, 0xe1, 0xf8, 0x60, 0xcd, 0xe1 },
            /* strd r4,r5,[sp,#-16]!; mov r5,r0 */
            { 0xf0, 0x41, 0x6d, 0xe1, 0x00, 0x50, 0xa0, 0xe1 }
        },

        .rva_lanes_vptr             = 0x06f2f530u,
        .rva_clip_vptr              = 0x06fdf72cu,
        .rva_track_vptr             = 0x06fe6ddcu,
        .rva_sequence_vptr          = 0x06fe647cu,
        .rva_project_vptr           = 0x06fe597cu,
        .rva_event_owner_vptr       = 0x06f33b28u,
        .rva_per_thread_queues_vptr = 0x06f4c4b0u,
        .rva_thread_queues_vptr     = 0x06f4c4c4u,

        .rva_drumprogram_vptr       = 0x06fe2b5cu,
        .rva_audioprogram_vptr      = 0x06fe1df8u,
        .rva_midiprogram_vptr       = 0x06fe4284u,
        .rva_pluginprogram_vptr     = 0x06fe499cu,
        .rva_cvprogram_vptr         = 0x06fe2970u,
        .rva_keygroupprogram_vptr   = 0x06fe33b4u,

        .off_root_project           = 0x270u,
        .off_root_lanes             = 0x798u,

        .off_lanes_columns          = 0x034u,
        .off_lanes_rows             = 0x048u,
        .off_lanes_root             = 0x178u,
        .off_lanes_command_factory  = 0x17cu,
        .off_lanes_command_manager  = 0x180u,
        .off_lanes_project          = 0x184u,
        .off_lanes_flag             = 0x1b8u,
        .off_lanes_track_vec        = 0x1bcu,
        .off_lanes_clip_pool        = 0x1c0u,

        .off_factory_queues         = 0x004u,
        .off_factory_project        = 0x014u,
        .off_queues_ui_subobj       = 0x004u,

        .off_project_cur_track      = 0x0a0u,
        .off_project_cur_sequence   = 0x0e4u,
        .off_project_sel_track      = 0x1b4u,
        .off_project_sel_row        = 0x1b8u,
        .off_project_sel_is_seq     = 0x1bcu,

        .off_clip_event_owner       = 0x3b8u,
        .off_event_owner_tree       = 0x030u,
        .off_event_owner_sentinel   = 0x034u,
        .off_event_owner_root       = 0x038u,
        .off_event_owner_left       = 0x03cu,
        .off_event_owner_right      = 0x040u,
        .off_event_owner_count      = 0x044u,
        .off_rb_node_payload        = 0x010u,

        .off_track_name             = 0x468u,
        .off_track_loop_mode        = 0x508u,
        .off_track_loop_len         = 0x510u,
        .off_track_loop_en          = 0x518u,
        .off_track_program          = 0x648u,
        .off_pluginprog_name        = 0x1c50u,
        .off_sequence_length        = 0x1a8u,

        .off_per_thread_depth       = 0x0f0u,

        .rva_clip_track             = 0x0103d9ecu,
        .rva_clip_lookup            = 0x0103e320u,
        .rva_clip_state             = 0x0103f240u,
        .rva_clip_create            = 0x0104481cu,
        .rva_clip_extent            = 0x0277b534u,
        .rva_clip_set_length        = 0x01b19a74u,
        .rva_track_set_length       = 0x01b203dcu,
        .rva_shared_release         = 0x00cdcd9cu,

        .rva_step_lower_bound       = 0x0278c7d4u,
        .rva_step_note_ctor         = 0x027a57f4u,
        .rva_step_set_insert        = 0x01196dc4u,
        .rva_step_set_release       = 0x020ce02cu,
        .rva_step_modified_release  = 0x020ce094u,
        .rva_step_command_factory   = 0x01b12884u,
        .rva_string_default         = 0x0096bb80u,
        .rva_string_destroy         = 0x00957d28u,

        .rva_sequencer_vptr         = 0x06fba990u,
        .rva_clip_players_vptr      = 0x06f3ccb0u,
        .off_lanes_sequencer        = 0x1a8u,
        .off_seq_playback           = 0x3ecu,
        .off_seq_clip_players       = 0x3f4u,
        .off_seq_transport          = 0x3fcu,
        .off_seq_clock              = 0x400u,
        .off_seq_timesig            = 0x2e8u,
        .off_seq_song               = 0x404u,
        .off_seq_master_tempo       = 0x1e8u,
        .off_seq_cur_sequence       = 0x22cu,
        .off_transport_state        = 0x258u,
        .off_song_active            = 0x10cu,
        .off_song_bpm               = 0x0e0u,
        .off_master_en              = 0x02cu,
        .off_master_bpm             = 0x058u,
        .off_sequence_bpm           = 0x08cu,
        .off_clock_tick             = 0x0a8u,
        .off_timesig_num            = 0x078u,
        .off_timesig_tpb            = 0x07cu,
        .off_playback_transport     = 0x078u,
        .off_transport_playing      = 0x114u,
        .rva_seq_get_now_tick       = 0x02059df4u,
        .rva_cp_get_clip_tick       = 0x0203b064u,
        .rva_cp_is_clip_playing     = 0x0203ae40u,

        .off_track_color            = 0x618u,
        .off_clip_pool_scenes       = 0x060u,
        .scene_stride               = 136u,
        .off_scene_name             = 0x010u,
        .off_scene_color            = 0x024u,

        .rva_lanes_launch_clip      = 0x0103f3bcu,
        .rva_lanes_launch_row       = 0x0103e1a8u,
        .rva_lanes_stop_track       = 0x0103e5c0u,
        .rva_lanes_stop_all         = 0x0103e7f4u,

        .off_root_engine_mode       = 0x118u,
        .rva_engine_mode_vptr       = 0x06f3597cu,
        .off_engine_mode_current    = 0x040u,
        .rva_modal_mgr_ptr          = 0x071ce348u,
        .rva_modal_mgr_vptr         = 0x06f283b4u,
        .off_modal_mgr_count        = 0x014u,

        .rva_seq_play               = 0x0206bcccu,
        .rva_seq_stop               = 0x020699a8u,
        .rva_playback_stop          = 0x02083cb8u
    },

    /* ----------------------------------------------------------------------
     * Gen 2 MPC OS 3.10.1.12 (/usr/bin/MPC, ELF64 AArch64 PIE)
     * Shared by MPC One G2, XL, Live III, Key 37 G2 (untested on hardware).
     * ---------------------------------------------------------------------- */
    {
        .name       = "gen2-3.10.1.12",
        .fw_version = "3.10.1.12",
        .arch       = CB_ARCH_AARCH64,
        .build_id   = {
            0x8b, 0x28, 0x17, 0x9d, 0x89, 0x27, 0x7a, 0x5f, 0x73, 0xc3,
            0x0b, 0xe9, 0x07, 0x40, 0x76, 0x6e, 0x61, 0x66, 0xb8, 0x37
        },

        .hook_len = 16u,
        .hook_rva = {
            0x01664488u, /* MpcClipLanes::MpcClipLanes entry (x0 = lanes, x1 = root) */
            0x01666ed0u, /* MpcClipLanes::~MpcClipLanes +16  (x0 = lanes) */
            0x030b2360u  /* PerThreadQueues::dispatch entry  (x0 = queues + 8) */
        },
        .hook_expected = {
            /* paciasp; stp x29,x30,[sp,#-96]!; mov x29,sp; stp x19,x20,[sp,#16] */
            { 0x3f, 0x23, 0x03, 0xd5, 0xfd, 0x7b, 0xba, 0xa9,
              0xfd, 0x03, 0x00, 0x91, 0xf3, 0x53, 0x01, 0xa9 },
            /* mov x29,sp; add x9,x1,#0x298; stp x19,x20,[sp,#16]; mov x20,x0 */
            { 0xfd, 0x03, 0x00, 0x91, 0x29, 0x60, 0x0a, 0x91,
              0xf3, 0x53, 0x01, 0xa9, 0xf4, 0x03, 0x00, 0xaa },
            /* paciasp; stp x29,x30,[sp,#-48]!; mov x29,sp; stp x19,x20,[sp,#16] */
            { 0x3f, 0x23, 0x03, 0xd5, 0xfd, 0x7b, 0xbd, 0xa9,
              0xfd, 0x03, 0x00, 0x91, 0xf3, 0x53, 0x01, 0xa9 }
        },

        .rva_lanes_vptr             = 0x07b5d298u,
        .rva_clip_vptr              = 0x07cb4a78u,
        .rva_track_vptr             = 0x07cc2dc8u,
        .rva_sequence_vptr          = 0x07cc1c60u,
        .rva_project_vptr           = 0x07cc08a0u,
        .rva_event_owner_vptr       = 0x07b65e80u,
        .rva_per_thread_queues_vptr = 0x07b95250u,
        .rva_thread_queues_vptr     = 0x07b952b0u,

        .rva_drumprogram_vptr       = 0x07cbade8u,
        .rva_audioprogram_vptr      = 0x07cb91b8u,
        .rva_midiprogram_vptr       = 0x07cbdc60u,
        .rva_pluginprogram_vptr     = 0x07cbe9f0u,
        .rva_cvprogram_vptr         = 0x07cba850u,
        .rva_keygroupprogram_vptr   = 0x07cbbda8u,

        .off_root_project           = 0x4b8u,
        .off_root_lanes             = 0xde8u,

        .off_lanes_columns          = 0x068u,
        .off_lanes_rows             = 0x090u,
        .off_lanes_root             = 0x2e8u,
        .off_lanes_command_factory  = 0x2f0u,
        .off_lanes_command_manager  = 0x2f8u,
        .off_lanes_project          = 0x300u,
        .off_lanes_flag             = 0x368u,
        .off_lanes_track_vec        = 0x370u,
        .off_lanes_clip_pool        = 0x378u,

        .off_factory_queues         = 0x008u,
        .off_factory_project        = 0x028u,
        .off_queues_ui_subobj       = 0x008u,

        .off_project_cur_track      = 0x140u,
        .off_project_cur_sequence   = 0x1c8u,
        .off_project_sel_track      = 0x368u,
        .off_project_sel_row        = 0x370u,
        .off_project_sel_is_seq     = 0x378u,

        .off_clip_event_owner       = 0x708u,
        .off_event_owner_tree       = 0x060u,
        .off_event_owner_sentinel   = 0x068u,
        .off_event_owner_root       = 0x070u,
        .off_event_owner_left       = 0x078u,
        .off_event_owner_right      = 0x080u,
        .off_event_owner_count      = 0x088u,
        .off_rb_node_payload        = 0x020u,

        .off_track_name             = 0x870u,
        .off_track_loop_mode        = 0x9a0u,
        .off_track_loop_len         = 0x9a8u,
        .off_track_loop_en          = 0x9b0u,
        .off_track_program          = 0xc08u,
        .off_pluginprog_name        = 0x2fd8u,
        .off_sequence_length        = 0x348u,

        .off_per_thread_depth       = 0x1c8u,

        .rva_clip_track             = 0x01659de0u,
        .rva_clip_lookup            = 0x0165a6a0u,
        .rva_clip_state             = 0x0165b480u,
        .rva_clip_create            = 0x01660cd0u,
        .rva_clip_extent            = 0x02aecc44u,
        .rva_clip_set_length        = 0x01fd1950u,
        .rva_track_set_length       = 0x01fd7ec0u,
        .rva_shared_release         = 0x0135c6c0u,

        .rva_step_lower_bound       = 0x02afbde0u,
        .rva_step_note_ctor         = 0x02b11660u,
        .rva_step_set_insert        = 0x01790880u,
        .rva_step_set_release       = 0x01b959a8u,
        .rva_step_modified_release  = 0x017270e0u,
        .rva_step_command_factory   = 0x01fcdb40u,
        .rva_string_default         = 0x01057cecu,
        .rva_string_destroy         = 0x01045a80u,

        .rva_sequencer_vptr         = 0x07c6c698u,
        .rva_clip_players_vptr      = 0x07b78220u,
        .off_lanes_sequencer        = 0x348u,
        .off_seq_playback           = 0x778u,
        .off_seq_clip_players       = 0x788u,
        .off_seq_transport          = 0x798u,
        .off_seq_clock              = 0x7a0u,
        .off_seq_timesig            = 0x5c0u,
        .off_seq_song               = 0x7a8u,
        .off_seq_master_tempo       = 0x3d0u,
        .off_seq_cur_sequence       = 0x450u,
        .off_transport_state        = 0x430u,
        .off_song_active            = 0x208u,
        .off_song_bpm               = 0x1b0u,
        .off_master_en              = 0x058u,
        .off_master_bpm             = 0x0b0u,
        .off_sequence_bpm           = 0x118u,
        .off_clock_tick             = 0x130u,
        .off_timesig_num            = 0x0e0u,
        .off_timesig_tpb            = 0x0e4u,
        .off_playback_transport     = 0x0f0u,
        .off_transport_playing      = 0x1f0u,
        .rva_seq_get_now_tick       = 0x02479140u,
        .rva_cp_get_clip_tick       = 0x0245e3a0u,
        .rva_cp_is_clip_playing     = 0x0245e1b0u,

        .off_track_color            = 0xba8u,
        .off_clip_pool_scenes       = 0x0c0u,
        .scene_stride               = 224u,
        .off_scene_name             = 0x020u,
        .off_scene_color            = 0x044u,

        .rva_lanes_launch_clip      = 0x0165b5e8u,
        .rva_lanes_launch_row       = 0x0165a560u,
        .rva_lanes_stop_track       = 0x0165a8c8u,
        .rva_lanes_stop_all         = 0x0165ab00u,

        .off_root_engine_mode       = 0x210u,
        .rva_engine_mode_vptr       = 0x07b69a38u,
        .off_engine_mode_current    = 0x080u,
        .rva_modal_mgr_ptr          = 0x07ff8ab0u,
        .rva_modal_mgr_vptr         = 0x07b49c90u,
        .off_modal_mgr_count        = 0x024u,

        .rva_seq_play               = 0x02489744u,
        .rva_seq_stop               = 0x02487840u,
        .rva_playback_stop          = 0x0249ef00u
    },

    /* ----------------------------------------------------------------------
     * Gen 2 MPC OS 3.11.0.12 (/usr/bin/MPC, ELF64 AArch64 PIE)
     * Shared by MPC One G2, XL, Live III, Key 37 G2 (untested on hardware).
     * Core and optional (pos, meta, launch, focus, transport) coordinates
     * mapped and verified offline against the extracted aarch64 binary.
     * ---------------------------------------------------------------------- */
    {
        .name       = "gen2-3.11.0.12",
        .fw_version = "3.11.0.12",
        .arch       = CB_ARCH_AARCH64,
        .build_id   = {
            0x85, 0x90, 0xa2, 0x35, 0x11, 0xe3, 0x1d, 0x5d, 0x0b, 0xa2,
            0x68, 0xab, 0x0e, 0xd2, 0xa0, 0xcd, 0xdb, 0xf2, 0x7c, 0x44
        },

        .hook_len = 16u,
        .hook_rva = {
            0x01679908u, /* MpcClipLanes::MpcClipLanes entry (x0 = lanes, x1 = root) */
            0x0167c350u, /* MpcClipLanes::~MpcClipLanes +16  (x0 = lanes) */
            0x0314c260u  /* PerThreadQueues::dispatch entry  (x0 = queues + 8) */
        },
        .hook_expected = {
            /* paciasp; stp x29,x30,[sp,#-96]!; mov x29,sp; stp x19,x20,[sp,#16] */
            { 0x3f, 0x23, 0x03, 0xd5, 0xfd, 0x7b, 0xba, 0xa9,
              0xfd, 0x03, 0x00, 0x91, 0xf3, 0x53, 0x01, 0xa9 },
            /* mov x29,sp; add x9,x1,#0xbc8; stp x19,x20,[sp,#16]; mov x20,x0 */
            { 0xfd, 0x03, 0x00, 0x91, 0x29, 0x20, 0x2f, 0x91,
              0xf3, 0x53, 0x01, 0xa9, 0xf4, 0x03, 0x00, 0xaa },
            /* paciasp; stp x29,x30,[sp,#-48]!; mov x29,sp; stp x19,x20,[sp,#16] */
            { 0x3f, 0x23, 0x03, 0xd5, 0xfd, 0x7b, 0xbd, 0xa9,
              0xfd, 0x03, 0x00, 0x91, 0xf3, 0x53, 0x01, 0xa9 }
        },

        .rva_lanes_vptr             = 0x07ca9bc8u,
        .rva_clip_vptr              = 0x07e039a0u,
        .rva_track_vptr             = 0x07e11fe8u,
        .rva_sequence_vptr          = 0x07e10e80u,
        .rva_project_vptr           = 0x07e0fac0u,
        .rva_event_owner_vptr       = 0x07cb27b0u,
        .rva_per_thread_queues_vptr = 0x07ce2680u,
        .rva_thread_queues_vptr     = 0x07ce26e0u,

        .rva_drumprogram_vptr       = 0x07e0a008u,
        .rva_audioprogram_vptr      = 0x07e083d8u,
        .rva_midiprogram_vptr       = 0x07e0ce80u,
        .rva_pluginprogram_vptr     = 0x07e0dc10u,
        .rva_cvprogram_vptr         = 0x07e09a70u,
        .rva_keygroupprogram_vptr   = 0x07e0afc8u,

        .off_root_project           = 0x4c0u,
        .off_root_lanes             = 0xe00u,

        .off_lanes_columns          = 0x068u,
        .off_lanes_rows             = 0x090u,
        .off_lanes_root             = 0x2e8u,
        .off_lanes_command_factory  = 0x2f0u,
        .off_lanes_command_manager  = 0x2f8u,
        .off_lanes_project          = 0x300u,
        .off_lanes_flag             = 0x368u,
        .off_lanes_track_vec        = 0x370u,
        .off_lanes_clip_pool        = 0x378u,

        .off_factory_queues         = 0x008u,
        .off_factory_project        = 0x028u,
        .off_queues_ui_subobj       = 0x008u,

        .off_project_cur_track      = 0x140u,
        .off_project_cur_sequence   = 0x1c8u,
        .off_project_sel_track      = 0x368u,
        .off_project_sel_row        = 0x370u,
        .off_project_sel_is_seq     = 0x378u,

        .off_clip_event_owner       = 0x708u,
        .off_event_owner_tree       = 0x060u,
        .off_event_owner_sentinel   = 0x068u,
        .off_event_owner_root       = 0x070u,
        .off_event_owner_left       = 0x078u,
        .off_event_owner_right      = 0x080u,
        .off_event_owner_count      = 0x088u,
        .off_rb_node_payload        = 0x020u,

        .off_track_name             = 0x870u,
        .off_track_loop_mode        = 0x9a0u,
        .off_track_loop_len         = 0x9a8u,
        .off_track_loop_en          = 0x9b0u,
        .off_track_program          = 0xc08u,
        .off_pluginprog_name        = 0x2fd8u,
        .off_sequence_length        = 0x348u,

        .off_per_thread_depth       = 0x1c8u,

        .rva_clip_track             = 0x0166f260u,
        .rva_clip_lookup            = 0x0166fb20u,
        .rva_clip_state             = 0x01670900u,
        .rva_clip_create            = 0x01676150u,
        .rva_clip_extent            = 0x02b66324u,
        .rva_clip_set_length        = 0x02016c10u,
        .rva_track_set_length       = 0x0201cec0u,
        .rva_shared_release         = 0x01370f80u,

        .rva_step_lower_bound       = 0x02b754c0u,
        .rva_step_note_ctor         = 0x02b8ad40u,
        .rva_step_set_insert        = 0x017a6300u,
        .rva_step_set_release       = 0x02539be0u,
        .rva_step_modified_release  = 0x02539c48u,
        .rva_step_command_factory   = 0x02012decu,
        .rva_string_default         = 0x0106c56cu,
        .rva_string_destroy         = 0x0105a300u,

        .rva_sequencer_vptr         = 0x07dba540u,
        .rva_clip_players_vptr      = 0x07cc4c68u,
        .off_lanes_sequencer        = 0x348u,
        .off_seq_playback           = 0x778u,
        .off_seq_clip_players       = 0x788u,
        .off_seq_transport          = 0x798u,
        .off_seq_clock              = 0x7a0u,
        .off_seq_timesig            = 0x5c0u,
        .off_seq_song               = 0x7a8u,
        .off_seq_master_tempo       = 0x3d0u,
        .off_seq_cur_sequence       = 0x450u,
        .off_transport_state        = 0x430u,
        .off_song_active            = 0x208u,
        .off_song_bpm               = 0x1b0u,
        .off_master_en              = 0x058u,
        .off_master_bpm             = 0x0b0u,
        .off_sequence_bpm           = 0x118u,
        .off_clock_tick             = 0x130u,
        .off_timesig_num            = 0x0e0u,
        .off_timesig_tpb            = 0x0e4u,
        .off_playback_transport     = 0x0f0u,
        .off_transport_playing      = 0x1f0u,
        .rva_seq_get_now_tick       = 0x024d1240u,
        .rva_cp_get_clip_tick       = 0x024b64a0u,
        .rva_cp_is_clip_playing     = 0x024b62b0u,

        .off_track_color            = 0xba8u,
        .off_clip_pool_scenes       = 0x0c0u,
        .scene_stride               = 224u,
        .off_scene_name             = 0x020u,
        .off_scene_color            = 0x044u,

        .rva_lanes_launch_clip      = 0x01670a68u,
        .rva_lanes_launch_row       = 0x0166f9e0u,
        .rva_lanes_stop_track       = 0x0166fd48u,
        .rva_lanes_stop_all         = 0x0166ff80u,

        .off_root_engine_mode       = 0x210u,
        .rva_engine_mode_vptr       = 0x07cb64f8u,
        .off_engine_mode_current    = 0x080u,
        .rva_modal_mgr_ptr          = 0x08148c90u,
        .rva_modal_mgr_vptr         = 0x07c965c0u,
        .off_modal_mgr_count        = 0x024u,

        .rva_seq_play               = 0x024e1884u,
        .rva_seq_stop               = 0x024df980u,
        .rva_playback_stop          = 0x024f7020u
    }
};

size_t cb_profile_count(void) {
    return sizeof(CB_PROFILES) / sizeof(CB_PROFILES[0]);
}

const CbProfile *cb_profile_at(size_t index) {
    if (index >= cb_profile_count()) return NULL;
    return &CB_PROFILES[index];
}

const CbProfile *cb_profile_find(CbArch arch, const uint8_t build_id[20]) {
    if (!build_id) return NULL;
    for (size_t i = 0; i < cb_profile_count(); i++) {
        if (CB_PROFILES[i].arch == arch &&
            memcmp(CB_PROFILES[i].build_id, build_id, 20) == 0) {
            return &CB_PROFILES[i];
        }
    }
    return NULL;
}

int cb_profile_verify_prologues(const CbProfile *prof,
                                const uint8_t *image_base,
                                size_t image_size) {
    if (!prof || !image_base) return 0;
    if (prof->hook_len == 0 || prof->hook_len > CB_MAX_HOOK_LEN) return 0;

    for (int i = 0; i < HOOK_COUNT; i++) {
        size_t rva = (size_t)prof->hook_rva[i];
        if (image_size != 0) {
            if (rva > image_size || (size_t)prof->hook_len > image_size - rva) {
                return 0;
            }
        }
        if (memcmp(image_base + rva, prof->hook_expected[i], prof->hook_len) != 0) {
            return 0;
        }
    }
    return 1;
}
