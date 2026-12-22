# SPDX-License-Identifier: CC0-1.0
"""Class loaders, group A: the player, agents and bosses, vehicles, switches, collectibles, lasers.

Each of these retail loaders reads the stream only through its parent's loader (LoadCollider, or
LoadAgent / LoadCollectible, which call it). What they do after it, ResolveObjectLinks,
FindOrGroupTriggeredEffects, CollectZoneChildren, ResolveAgentClip(s), FindFirstObjectById and
StartAndDetachObject, resolves links among objects already read and takes no stream.
"""

from . import common
from .registry import loader


@loader("LoadPlayer")
def load_player(s, obj, ctx):
    """LoadPlayer (src/game/player.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadAgent")
def load_agent(s, obj, ctx):
    """LoadAgent (src/game/agent.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadMuggshotBoss")
def load_muggshot_boss(s, obj, ctx):
    """LoadMuggshotBoss (src/game/muggshot_boss.cpp)."""
    load_agent(s, obj, ctx)


@loader("LoadMzRubyBoss")
def load_mz_ruby_boss(s, obj, ctx):
    """LoadMzRubyBoss (src/game/mz_ruby_boss.cpp)."""
    load_agent(s, obj, ctx)


@loader("LoadMzRubyDodgeCollider")
def load_mz_ruby_dodge_collider(s, obj, ctx):
    """LoadMzRubyDodgeCollider (src/game/mz_ruby_boss.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadSubmarine")
def load_submarine(s, obj, ctx):
    """LoadSubmarine (src/game/chest_hunt.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadSwampSkiff")
def load_swamp_skiff(s, obj, ctx):
    """LoadSwampSkiff (src/game/swamp_skiff.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadMaskedCollider")
def load_masked_collider(s, obj, ctx):
    """LoadMaskedCollider (src/game/switch.cpp); the receiver lookup reads nothing."""
    common.load_collider(s, obj, ctx)


@loader("LoadSwitch")
def load_switch(s, obj, ctx):
    """LoadSwitch (src/game/switch.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadTriggerVolume")
def load_trigger_volume(s, obj, ctx):
    """LoadTriggerVolume (src/game/switch.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadCollectible")
def load_collectible(s, obj, ctx):
    """LoadCollectible (src/game/collectible.cpp)."""
    common.load_collider(s, obj, ctx)


@loader("LoadClueBottle")
def load_clue_bottle(s, obj, ctx):
    """LoadClueBottle (src/game/collectible.cpp); the keyframe lookup reads nothing."""
    load_collectible(s, obj, ctx)


@loader("LoadLaser")
def load_laser(s, obj, ctx):
    """LoadLaser (src/game/security_device.cpp)."""
    common.load_collider(s, obj, ctx)
