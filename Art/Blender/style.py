"""Numbers from the art style guide (Claude Doc "Hero-RTS art style guide", decisions of 2026-12-20).

Every proportion, colour and budget the Blender scripts use lives here, so a change to the guide
is a change to this one file. Colours are sRGB tuples, as artlib paints them.
"""


def _hex(code):
    code = code.lstrip('#')
    return tuple(round(int(code[i:i + 2], 16) / 255.0, 3) for i in (0, 2, 4))


# ---------------------------------------------------------------------------------------------
# World palette: earthy and mid-value, so team colour is the loudest thing on the field.
# ---------------------------------------------------------------------------------------------
SKIN = _hex('#D49A76')
SKIN_TAN = _hex('#B07A55')
SKIN_DEEP = _hex('#7A4E33')
STEEL = _hex('#A8ADB8')
IRON = _hex('#5C5E66')
GOLD = _hex('#C9963A')          # trim: the hero, plus Age 3 gear
LEATHER = _hex('#734A2B')
LEATHER_DARK = _hex('#452B1A')
FUR = _hex('#664F38')
CLOTH = _hex('#806647')
CLOTH_DARK = _hex('#4C453D')
WOOD = _hex('#8F6138')
WOOD_DARK = _hex('#543821')
STONE = _hex('#A39E94')
STONE_DARK = _hex('#75736E')
PLASTER = _hex('#D6C8A4')       # darker than v1 so banners beat the walls
SHINGLE = _hex('#6E4A36')       # tile and shingle roofs: off the red team hue
SLATE = _hex('#5E6168')         # Age 3 roofs
THATCH = _hex('#C7A35C')
STRAW = _hex('#E0C26B')
HAIR = _hex('#4C301C')
HAIR_LIGHT = _hex('#B5763A')
HAIR_GREY = _hex('#9A8C7A')     # warm grey, so it never reads as steel
BEARD = _hex('#854A24')
BONE = _hex('#EBDEBD')
DARK = _hex('#141417')
GLASS = _hex('#333D4C')
SCORCH = _hex('#3A3330')

# Ground and nature. Grass is a dry olive, well off the green team's hue and saturation, and
# lighter or darker than the units' own mid values; harvestable stone is the palest rock.
GRASS = _hex('#83874F')
GRASS_MID = _hex('#7B7F4B')
GRASS_DRY = _hex('#8E8A56')
GRASS_TUFT = _hex('#9C9A5E')
DIRT = _hex('#9A8160')
DIRT_EDGE = _hex('#8C8156')
FOREST_FLOOR = _hex('#6A6440')
HILL = _hex('#646A42')
PINE = _hex('#4F6A45')
PINE_DARK = _hex('#40573B')
FIR = _hex('#374A3A')
MOSS = _hex('#6F7A48')
CLIFF = _hex('#7C766B')
CLIFF_DARK = _hex('#625D55')
ORE_STONE = _hex('#BDB8AC')

# Team slots are multiplied by the team colour in M_HeroArtTeam. TEAM at full value shows the
# team colour exactly; TEAM_DIM is the dim shade for backs and capes.
TEAM = (1.0, 1.0, 1.0)
TEAM_DIM = (0.70, 0.70, 0.70)

# Team colours (sRGB). The game's copy is UHeroCharacterArtComponent::TeamColor; keep them equal.
TEAM_COLOURS = [_hex('#2D6BE0'), _hex('#D8352A'), _hex('#2FA84F'), _hex('#8E4FD6')]
NEUTRAL_TEAM = _hex('#77756F')

# ---------------------------------------------------------------------------------------------
# Proportions. H = height in metres, heads = H / head height (jaw and beard, not the helmet),
# sw / hw = shoulder and hip half-widths. hands, feet and weapon are scales against realistic.
# ---------------------------------------------------------------------------------------------
ROLES = {
    'hero':   dict(H=2.20, heads=6.0, sw=0.34, hw=0.13, hands=1.5, feet=1.3, weapon=1.3,
                   leg_r=0.12, arm_r=0.095),
    'troop':  dict(H=1.80, heads=5.5, sw=0.25, hw=0.105, hands=1.4, feet=1.3, weapon=1.2,
                   leg_r=0.09, arm_r=0.072),
    'worker': dict(H=1.50, heads=5.0, sw=0.19, hw=0.09, hands=1.4, feet=1.3, weapon=1.2,
                   leg_r=0.08, arm_r=0.064),
}

# Body landmarks as fractions of the height up to the chin (B = H - head height).
# The pelvis at 0.56 B is about 0.46 H: short legs, a stocky build.
BODY = dict(pelvis=0.56, spine=0.66, chest=0.79, neck=0.935, shoulder=0.925, elbow=0.72,
            wrist=0.49, grip=0.455, hand_end=0.43, knee=0.30, ankle=0.055)

# Torso wedge: chest top width over hip width.
CHEST_WEDGE = {'hero': 1.4, 'troop': 1.15}

# Hero gear grows about 10% per age (shoulder pads, helm, crest).
AGE_GROWTH = {1: 1.0, 2: 1.1, 3: 1.21}

# Troop head variants: (skin, hair colour, facial hair).
HEAD_VARIANTS = [
    (SKIN, HAIR, 'moustache'),
    (SKIN_TAN, HAIR_LIGHT, 'beard'),
    (SKIN_DEEP, HAIR_GREY, 'stubble'),
]

# ---------------------------------------------------------------------------------------------
# Bevels (metres): every box gets one unless it asks for none.
# ---------------------------------------------------------------------------------------------
CHARACTER_BEVEL = 0.015
BUILDING_BEVEL = 0.05

# ---------------------------------------------------------------------------------------------
# LOD0 triangle budgets: the build fails when an asset goes over.
# ---------------------------------------------------------------------------------------------
BUDGETS = {
    'SK_Warlord': 6000,
    'SK_Soldier': 2500,
    'SK_Worker': 1600,
    'SM_TownHall': 9000,
    'SM_Barracks': 6000,
    'SM_Tower': 3500,
    # Resource nodes: 200 to 600 each.
    'SM_Pine': 600,
    'SM_StoneDeposit': 600,
    # Scenery, a handful on the map.
    'SM_Outcrop': 1500,
    'SM_OldRing': 2500,
    'SM_Shrine': 1500,
    'SM_Ruin': 4000,
    # One each: the whole ground sheet, and all the hill trees and grass together.
    'SM_Ground': 45000,
    'SM_Backdrop': 45000,
    'SM_GearChest': 1500,
    'SM_GearChestOpen': 1500,
}
WEAPON_BUDGET = 800


def budget_for(name):
    """LOD0 triangle budget for an exported asset name such as SK_Soldier_A2_V3."""
    for key, value in BUDGETS.items():
        if name == key or name.startswith(key + '_'):
            return value
    return WEAPON_BUDGET if name.startswith('SM_') else None
