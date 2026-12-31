#!/usr/bin/env python3
"""Rule-by-rule checks, run against the real ROM."""
import io
import sys
import traceback

from harness import LIVE, OFF, PLUNGER, QUEUED, TRANSIT, WELL, Game

game = Game()
game.start()
_snapshot = io.BytesIO()
game.pyboy.save_state(_snapshot)


def fresh():
    _snapshot.seek(0)
    game.pyboy.load_state(_snapshot)
    return game


def approach(g, x, y, vx, vy, frames=12):
    g.set_ball(x, y, vx, vy)
    g.tick(frames)


# tile centres of the twelve targets, and the direction to hit each from
TARGETS = [(12, 156), (12, 164), (12, 172), (140, 156), (140, 164), (140, 172),
           (36, 44), (28, 52), (20, 60), (52, 20), (60, 20), (68, 20)]
AIM = [(10, 0, -2, 0)] * 3 + [(-10, 0, 2, 0)] * 3 + [(9, 9, -2, -2)] * 3 + \
      [(-2, -10, 0, 2)] * 3       # the north bank, from above


def hit_target(g, i):
    tx, ty = TARGETS[i]
    dx, dy, vx, vy = AIM[i]
    approach(g, tx + dx, ty + dy, vx, vy, 5)
    g.park()
    g.tick(2)


def complete_bank(g, bank):
    """Knock down all three, one at a time."""
    for k in range(3):
        i = bank * 3 + k
        if g.read("target_up", i):
            hit_target(g, i)


def test_new_game():
    g = fresh()
    assert g.states() == [PLUNGER, OFF, OFF]
    assert g.score == 0 and g.read("ball_number") == 1 and g.read("bonus_x") == 1


def test_plunger_launches_onto_table():
    for hold in (5, 30, 60):
        g = fresh()
        g.press("down", frames=hold, then=1)
        assert g.ball()["vy"] < -3
        for _ in range(90):
            g.tick()
            if g.ball()["x"] < 140:
                break
        assert g.ball()["x"] < 140, f"hold {hold}: ball stayed in the lane"


def test_flippers_move_and_return():
    g = fresh()
    for button, side in (("left", 0), ("a", 1)):
        g.pyboy.button_press(button)
        g.tick(10)
        assert g.read("flip_pos", side) == 6
        g.pyboy.button_release(button)
        g.tick(10)
        assert g.read("flip_pos", side) == 0


def test_every_target_falls_and_scores():
    for i in range(12):
        g = fresh()
        hit_target(g, i)
        assert not g.read("target_up", i), f"target {i} still up"
        assert g.score == 1000, (i, g.score)


def test_bank_scores_and_lights_right_ward_first():
    g = fresh()
    complete_bank(g, 0)
    assert g.score == 13000, g.score
    assert g.read("ward_lit", 1) and not g.read("ward_lit", 0)
    assert all(g.read("target_up", i) for i in range(3)), "bank did not reset"
    assert not g.read("lock_lit"), "a yard bank must not light the lock"
    complete_bank(g, 1)
    assert g.read("ward_lit", 0) and g.read("ward_lit", 1)


def test_bank_times_out():
    g = fresh()
    hit_target(g, 0)
    for _ in range(45):                     # about 500 of the 540 frames
        g.park()
        g.tick(10)
    assert not g.read("target_up", 0), "reset too early"
    for _ in range(8):
        g.park()
        g.tick(10)
    assert g.read("target_up", 0), "bank never reset"


def test_keep_bank_lights_dungeon():
    g = fresh()
    complete_bank(g, 3)
    assert g.read("lock_lit")


def test_barbican_raises_multiplier_to_five():
    g = fresh()
    for n in range(6):
        x = 46 if n % 2 == 0 else 104
        approach(g, x, 150, 0, -3, 8)
        assert g.ball()["state"] == TRANSIT, f"shot {n} missed the loop"
        g.tick(40)
        assert g.ball()["state"] == LIVE
        assert g.read("bonus_x") == min(5, n + 2)
        assert g.read("lock_lit")
        g.park()
        g.tick(2)


def test_stairs_reach_the_keep():
    for x in (21, 131):
        g = fresh()
        approach(g, x, 150, 0, -3, 8)
        assert g.ball()["state"] == TRANSIT, f"stair at x={x}"
        g.tick(32)
        b = g.ball()
        assert b["state"] == LIVE and b["y"] < 110, b
        assert g.score >= 3000


def test_slow_ball_does_not_climb_stair():
    g = fresh()
    approach(g, 21, 137, 0, -0.3, 20)
    assert g.ball()["state"] == LIVE


def test_keep_drain_drops_to_yard():
    g = fresh()
    approach(g, 76, 108, 0, 1.5, 12)
    b = g.ball()
    assert b["state"] == LIVE and b["y"] > 140, b


def lock_one(g):
    g.write("lock_lit", 1)
    g.set_ball(137, 25)
    g.tick(3)


def test_dungeon_locks_and_serves_again():
    g = fresh()
    lock_one(g)
    assert g.read("locks") == 1
    assert g.states().count(PLUNGER) == 1
    assert not g.read("lock_lit")


def test_unlit_dungeon_keeps_ball_in_play():
    g = fresh()
    approach(g, 137, 25, 0, 0, 3)
    assert g.ball()["state"] == LIVE and g.read("locks") == 0


def test_third_lock_starts_three_ball_siege():
    g = fresh()
    for _ in range(3):
        lock_one(g)
    assert g.read("siege")
    most = 0
    for _ in range(14):
        g.tick(10)
        most = max(most, sum(s == LIVE for s in g.states()))
    assert most == 3, most


def test_well_releases_locks_and_multiplies_scores():
    g = fresh()
    lock_one(g)
    lock_one(g)
    g.set_ball(76, 164, state=LIVE)
    g.tick(3)
    assert g.read("siege")
    g.tick(100)
    assert sum(s != OFF for s in g.states()) == 3, g.states()
    for i in range(3):
        g.park(i)
    for i in range(1, 3):
        g.set_ball(40 + 30 * i, 60, i=i)
    before = g.score
    g.set_ball(12 + 10, 164, -2, 0, i=0)    # one target, three balls
    g.tick(8)
    assert g.score - before == 3000, g.score - before


def test_siege_ends_with_one_ball_left():
    g = fresh()
    lock_one(g)
    g.set_ball(76, 164)
    g.tick(110)
    assert g.read("siege")
    g.set_ball(76, 252, 0, 1, i=0)
    g.set_ball(76, 90, i=1)
    g.tick(4)
    assert not g.read("siege")
    assert g.read("ball_number") == 1


def test_ward_grips_then_feeds_inlane():
    for side, button, x in ((0, "up", 28), (1, "b", 124)):
        g = fresh()
        g.write("ward_lit", 1, side)
        g.set_ball(x, 180, 0, 1)
        g.pyboy.button_press(button)
        g.tick(90)
        b = g.ball()
        assert abs(b["x"] - x) < 3 and abs(b["y"] - 188) < 3, b
        assert not g.read("ward_lit", side), "charge not spent"
        g.pyboy.button_release(button)
        g.tick(20)
        b = g.ball()
        inlane = 17 < b["x"] < 40 if side == 0 else 112 < b["x"] < 135
        assert inlane and b["y"] > 195, b


def test_unlit_ward_does_nothing():
    g = fresh()
    g.set_ball(28, 180, 0, 1)
    g.pyboy.button_press("up")
    g.tick(30)
    g.pyboy.button_release("up")
    assert g.ball()["y"] > 200


def test_right_inlane_lights_windmill():
    g = fresh()
    approach(g, 126, 201, 0, 0.5, 4)
    assert g.read("spin_lit", size=2)
    before = g.score
    g.set_ball(21, 150, 0, -3)
    g.tick(80)
    assert g.score - before >= 3000 + 2500, g.score - before


def test_extra_ball_from_all_four_banks():
    g = fresh()
    for bank in range(4):
        complete_bank(g, bank)
    assert g.read("eb_stair_lit")
    approach(g, 21, 150, 0, -3, 8)
    assert g.read("extra_balls") == 1
    g.tick(40)
    g.set_ball(76, 252, 0, 1)
    g.tick(170)
    assert g.read("ball_number") == 1 and g.read("extra_balls") == 0
    assert g.states()[0] == PLUNGER


def test_bonus_is_multiplied():
    g = fresh()
    g.write("bonus_units", 7)
    g.write("bonus_x", 3)
    g.set_ball(76, 252, 0, 1)
    g.tick(4)
    assert g.score == 21000, g.score
    g.tick(170)
    assert g.read("ball_number") == 2


def test_last_chance_frees_locked_ball():
    g = fresh()
    g.write("ball_number", 3)
    lock_one(g)
    g.set_ball(11, 233, 0, 1, i=g.states().index(PLUNGER))
    g.tick(80)
    assert g.read("locks") == 0 and not g.read("siege")
    assert LIVE in g.states()


def test_tilt_kills_flippers_and_bonus():
    g = fresh()
    g.park()
    for _ in range(4):
        g.press("select", frames=2, then=4)
        g.park()
    assert g.read("tilted")
    g.pyboy.button_press("left")
    g.tick(8)
    assert g.read("flip_pos", 0) == 0
    g.pyboy.button_release("left")
    g.write("bonus_units", 9)
    before = g.score
    g.set_ball(76, 252, 0, 1)
    g.tick(170)
    assert g.score == before and not g.read("tilted")


def test_pause_freezes_play():
    g = fresh()
    g.set_ball(76, 60)
    g.press("start")
    y = g.ball()["y"]
    g.tick(60)
    assert g.ball()["y"] == y
    g.press("start")
    assert g.ball()["y"] > y


def test_game_over_keeps_high_score():
    g = fresh()
    g.write("score", 123400, size=4)
    for _ in range(3):
        g.set_ball(76, 252, 0, 1)
        g.tick(170)
    g.tick(200)
    assert g.read("high_score", size=4) >= 123400
    g.press("start", then=40)
    g.press("start", then=40)
    assert g.score == 0 and g.read("ball_number") == 1
    assert g.read("high_score", size=4) >= 123400


if __name__ == "__main__":
    failed = 0
    tests = [(n, f) for n, f in list(globals().items()) if n.startswith("test_")]
    for name, test in tests:
        try:
            test()
            print(f"ok    {name}")
        except Exception:
            failed += 1
            print(f"FAIL  {name}")
            traceback.print_exc(limit=3)
    print(f"{len(tests) - failed}/{len(tests)} passed")
    sys.exit(1 if failed else 0)
