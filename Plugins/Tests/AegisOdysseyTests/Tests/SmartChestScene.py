"""Run with the test plugin enabled in an editor opened on TestMap. Uses PIE objects only."""
import json
import math
import os
from pathlib import Path
import time
import traceback

import unreal as ue


class SmartChestScene:
    def __init__(self):
        self.editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
        self.level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
        self.output = Path(os.environ.get("AO_CHEST_SCENE_OUTPUT", ue.Paths.project_saved_dir() + "/SmartChestScene"))
        self.output.mkdir(parents=True, exist_ok=True)
        self.events = {}
        self.phase = "setup"
        self.started = self.entered = time.monotonic()
        self.summoned = False
        self.sent_key_up = False
        self.api = ue.SmartObjectLibrary
        if self.editor.get_editor_world().get_name() != "TestMap" or self.editor.get_game_world():
            raise RuntimeError("Open TestMap and stop the current PIE session before running the chest scene.")
        ue.EditorPythonScripting.set_keep_python_script_alive(True)
        self.handle = ue.register_slate_post_tick_callback(self.tick)
        self.level.editor_request_begin_play()

    def record(self, key, value):
        self.events[key] = value
        ue.log("AO_CHEST_SCENE " + key + " " + str(value))
        (self.output / "results.json").write_text(json.dumps(self.events, indent=2), encoding="utf-8")

    def go(self, phase):
        self.phase, self.entered = phase, time.monotonic()

    def console(self, command):
        ue.SystemLibrary.execute_console_command(self.world, command, self.pc)

    def shot(self, name):
        if os.environ.get("AO_CHEST_SCENE_UNATTENDED") != "1":
            self.console("Shot -showui -nosuffix filename=" + (self.output / (name + ".png")).as_posix())

    def aim(self):
        camera = ue.GameplayStatics.get_player_camera_manager(self.world, 0)
        wanted = ue.MathLibrary.find_look_at_rotation(camera.get_camera_location(), self.chest.get_actor_location())
        delta = ue.MathLibrary.normalized_delta_rotator(wanted, camera.get_camera_rotation())
        rot = self.pc.get_control_rotation()
        self.pc.set_control_rotation(ue.Rotator(0, rot.pitch + max(-9, min(9, delta.pitch)), rot.yaw + max(-9, min(9, delta.yaw))))

    def has_prompt(self):
        for ability in ue.ObjectIterator(ue.AOGameplayAbility_Interact):
            if ability.get_world() == self.world and ability.get_avatar_actor_from_actor_info() == self.player:
                if any(self.chest.get_path_name() in str(option.interactable_target) for option in ability.get_current_interaction_options()):
                    return True
        return False

    def press_e(self):
        self.console("Input.+key E")
        self.sent_key_up = False

    def release_e(self):
        if not self.sent_key_up:
            self.console("Input.-key E")
            self.sent_key_up = True

    def setup(self):
        self.world = self.editor.get_game_world()
        if not self.world or time.monotonic() - self.entered < 4:
            return
        self.pc = ue.GameplayStatics.get_player_controller(self.world, 0)
        self.player = self.pc.get_controlled_pawn() if self.pc else None
        if not isinstance(self.player, ue.AOCharacter):
            return
        chest_class = ue.load_class(None, "/Game/Games/Interaction/Container/Chest/BP_Chest.BP_Chest_C")
        chests = ue.GameplayStatics.get_all_actors_of_class(self.world, chest_class)
        if not chests and not self.summoned:
            self.console("Summon " + chest_class.get_path_name())
            self.summoned = True
            return
        bots = [c for c in ue.GameplayStatics.get_all_actors_of_class(self.world, ue.AOAIPlayerBotController)
                if isinstance(c.get_controlled_pawn(), ue.AOCharacter)]
        if not chests or not bots:
            return
        self.chest = min(chests, key=lambda c: c.get_distance_to(self.player))
        self.ai = bots[0]
        self.npc = self.ai.get_controlled_pawn()
        self.session = self.pc.get_component_by_class(ue.AOInteractionSessionComponent)
        # The project starts the NPC's StateTrees on the pawn when it is possessed.
        for tree in self.npc.get_components_by_class(ue.StateTreeComponent):
            tree.stop_logic("Isolated Smart Object scene")
            tree.set_component_tick_enabled(False)
        if self.ai.brain_component:
            self.ai.brain_component.stop_logic("Isolated Smart Object scene")
        self.ai.stop_movement()
        self.chest.set_actor_location_and_rotation(self.player.get_actor_location() + ue.Vector(125, 0, -58),
                                                   ue.Rotator(0, 0, 0), False, True)
        self.npc.set_actor_location(self.chest.get_actor_location() + ue.Vector(0, -480, 65), False, True)
        self.component = ue.ChestSlotTestBehavior.install_on_test_actor(self.chest)
        assert self.component and not self.session.has_active_session()
        self.objects = next(obj for obj in ue.ObjectIterator(ue.SmartObjectSubsystem) if obj.get_outer() == self.world)
        query = ue.SmartObjectRequestFilter()
        query.behavior_definition_classes = [ue.ChestSlotTestBehavior]
        matches = self.api.find_smart_objects_in_component(query, self.component, self.npc)
        assert len(matches) == 1, matches
        self.slot = matches[0].slot_handle
        self.record("scene", dict(world=self.world.get_name(), chest=self.chest.get_name(), ai=self.npc.get_name()))
        self.go("aim_first")

    def claim(self, pawn):
        return self.api.mark_smart_object_slot_as_claimed(self.world, self.slot, pawn)

    def deposit(self):
        quickbar = self.player.get_component_by_class(ue.AOQuickBarComponent)
        initial = set(quickbar.get_all_items())
        self.console("GiveItem 4 1")
        gained = set(quickbar.get_all_items()) - initial
        assert len(gained) == 1, "Expected one new rock in player's quickbar"
        self.item = gained.pop()
        self.inventory = self.chest.get_chest_inventory_component()
        self.index = next(i for i in range(len(self.inventory.get_all_lists())) if not self.inventory.has_item_at_slot(i))
        quickbar.when_item_exchange(self.inventory, quickbar.find_inventory_slot_index_from_instance(self.item), self.index)
        assert self.item in self.inventory.get_all_items() and self.item not in quickbar.get_all_items()
        self.record("player_deposited", self.item.get_name())

    def distance(self):
        delta = self.npc.get_actor_location() - self.destination
        return math.hypot(delta.x, delta.y)

    def tick(self, dt):
        try:
            self.run_phase(time.monotonic() - self.entered)
        except Exception:
            self.record("error", self.phase + "\n" + traceback.format_exc())
            self.finish()

    def run_phase(self, age):
        if age > 70:
            raise RuntimeError("Timed out in " + self.phase)
        if self.phase == "setup":
            self.setup()
        elif self.phase in ("aim_first", "aim_again"):
            self.aim()
            if self.has_prompt() and age > 1:
                self.press_e()
                self.go("open_first" if self.phase == "aim_first" else "open_again")
        elif self.phase == "open_first" and age > 0.25:
            self.release_e()
            if self.session.get_current_interactable_actor() != self.chest:
                return
            self.record("player_e_opened", True)
            self.deposit()
            self.ai_claim = self.claim(self.npc)
            self.record("ai_reserved_while_player_ui_open", self.api.is_valid_smart_object_claim_handle(self.ai_claim))
            self.shot("01-player-container")
            self.go("close_first")
        elif self.phase == "close_first" and age > 1:
            self.session.request_close_current_session()
            self.go("navigate")
        elif self.phase == "navigate" and not self.session.has_active_session():
            if not self.api.is_valid_smart_object_claim_handle(self.ai_claim):
                self.ai_claim = self.claim(self.npc)
            assert self.api.is_valid_smart_object_claim_handle(self.ai_claim)
            self.destination = self.objects.get_slot_transform(self.ai_claim).translation
            self.start_distance = self.distance()
            assert self.start_distance > 300, (self.npc.get_actor_location(), self.destination)
            request = self.ai.move_to_location(self.destination, 35, False, True, True, False, None, False)
            self.record("navigation", dict(start_distance_cm=round(self.start_distance), request=str(request)))
            self.go("walk")
        elif self.phase == "walk":
            distance = self.distance()
            if distance < self.start_distance - 50 and "walk_progress_cm" not in self.events:
                self.record("walk_progress_cm", round(self.start_distance - distance))
            if distance > 65:
                return
            assert self.api.mark_smart_object_slot_as_occupied(self.world, self.ai_claim, ue.ChestSlotTestBehavior)
            self.record("ai_arrived_and_occupied_cm", round(distance))
            competitor = self.claim(self.player)
            self.record("second_slot_claim_rejected", not self.api.is_valid_smart_object_claim_handle(competitor))
            assert not self.api.is_valid_smart_object_claim_handle(competitor)
            self.shot("02-ai-at-chest")
            self.go("aim_again")
        elif self.phase == "open_again" and age > 0.25:
            self.release_e()
            opened = self.session.get_current_interactable_actor() == self.chest
            if not opened and age < 2:
                return
            self.record("player_e_opened_during_ai_occupation", opened)
            self.shot("03-player-retry")
            self.go("take")
        elif self.phase == "take" and age > 1:
            if self.session.has_active_session():
                self.session.request_close_current_session()
            assert self.item in self.inventory.get_all_items()
            transferred = self.chest.transfer_item_to_interactor_inventory(self.npc, self.index, -1)
            in_npc = any(self.item in component.get_all_items() for component in self.npc.get_components_by_class(ue.AOInventoryComponent))
            self.record("transfer", dict(returned=transferred, same_item_in_ai=in_npc, still_in_chest=self.item in self.inventory.get_all_items()))
            assert transferred and in_npc and self.item not in self.inventory.get_all_items()
            assert not self.chest.transfer_item_to_interactor_inventory(self.npc, self.index, -1)
            assert self.api.mark_smart_object_slot_as_free(self.world, self.ai_claim)
            retry = self.claim(self.player)
            assert self.api.is_valid_smart_object_claim_handle(retry)
            assert self.api.mark_smart_object_slot_as_free(self.world, retry)
            self.record("slot_available_again", True)
            self.record("finished", True)
            self.go("handoff")
        elif self.phase == "handoff" and age > 1:
            if os.environ.get("AO_CHEST_SCENE_UNATTENDED") != "1":
                self.ai_claim = self.claim(self.npc)
                assert self.api.mark_smart_object_slot_as_occupied(self.world, self.ai_claim, ue.ChestSlotTestBehavior)
                self.record("manual_retest_ai_holds_slot", True)
                ue.SystemLibrary.print_string(self.world, "AI 正占用箱子使用位。对准箱子按 E 可复查。", duration=120)
            self.shot("04-playable")
            self.finish()

    def finish(self):
        ue.unregister_slate_post_tick_callback(self.handle)
        ue.EditorPythonScripting.set_keep_python_script_alive(False)
        if os.environ.get("AO_CHEST_SCENE_UNATTENDED") == "1":
            ue.SystemLibrary.quit_editor()


scene = SmartChestScene()

