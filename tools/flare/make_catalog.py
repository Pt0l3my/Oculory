#!/usr/bin/env python3
"""Writes Flare's catalogue (dist/SKSE/Plugins/Oculory/flare_shop.json): what the Flare shop sells.

Each item: id, kind (name, chat, frame, adorn, filter, badge, emoji, bg), name, desc, price (Flare points), tier (the
flare tier it needs, 0 none), faction (a badge id: its wares; buying raises that faction's fame, members pay less),
season (a Tamriel holiday: sold only around it), members (a secret guild's wares: sold to its members only, as its badge
shows only to them), unlock (2.5.0: not for sale at any price: the mark that earns it, with how in words), style (how
cosmetics.js draws it) and colors.
Run from the repository: python3 tools/flare/make_catalog.py
"""
import json, pathlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'flare_shop.json'
items = []


def add(id, kind, name, desc, price, style, colors=(), tier=0, faction='', season='', members=False):
    items.append({'id': id, 'kind': kind, 'name': name, 'desc': desc, 'price': price, 'tier': tier, 'faction': faction,
                  'season': season, 'members': members, 'style': style, 'colors': list(colors)})


# ---- name effects ----------------------------------------------------------------------------------------------------
add('name_ember', 'name', 'Emberglow', 'Your name smoulders like a hearth at dusk.', 600, 'ember')
add('name_frost', 'name', 'Frostbite', 'A breath of the Sea of Ghosts on every letter.', 600, 'frost')
add('name_verdant', 'name', 'Verdant', 'Green as the Reach after rain.', 500, 'verdant')
add('name_gold', 'name', 'Septim Shimmer', 'A coin-bright sheen that rolls across your name.', 900, 'gold')
add('name_shadow', 'name', 'Shadowmist', 'Your name drifts in and out of the dark.', 1200, 'shadow', tier=2)
add('name_dwemer', 'name', 'Tonal Pulse', 'The hum of the Dwemer lattice beats in your name.', 1400, 'dwemer', tier=3)
add('name_aurora', 'name', 'Aurora', 'The northern lights ripple across your name.', 2000, 'aurora', tier=4)
add('name_bloodmoon', 'name', 'Blood Moon', 'Red light, as on the night of the hunt.', 1800, 'bloodmoon', tier=3)
add('name_ghost', 'name', 'Spectral', 'Pale and faintly see-through, like a shade in Soul Cairn.', 1500, 'ghost', tier=2)
add('name_madness', 'name', 'Madgod\'s Whimsy', 'Every colour at once. Cheese is involved.', 2500, 'madness', tier=4)
add('name_thuum', 'name', 'Thu\'um', 'Your name shakes like a shout on the Throat of the World.', 3500, 'thuum', tier=6)

# ---- chat effects ----------------------------------------------------------------------------------------------------
add('chat_parchment', 'chat', 'Parchment', 'Your messages on old vellum.', 500, 'parchment')
add('chat_frost', 'chat', 'Frosted Glass', 'Rime creeps along the edges of your messages.', 700, 'frost')
add('chat_ember', 'chat', 'Ember Trail', 'A warm glow under every word.', 700, 'ember')
add('chat_nordic', 'chat', 'Nordic Knotwork', 'Carved borders in the old Nord style.', 900, 'nordic')
add('chat_dwemer', 'chat', 'Dwemer Plate', 'Brass plating and rivets.', 1200, 'dwemer', tier=2)
add('chat_starfall', 'chat', 'Starfall', 'Stars drift behind your words.', 1600, 'starfall', tier=3)
add('chat_daedric', 'chat', 'Daedric Script', 'Your messages framed in Oblivion\'s runes.', 2000, 'daedric', tier=4)
add('chat_void', 'chat', 'Void', 'The Evergloam behind your words.', 2400, 'void', tier=5)

# ---- avatar frames ---------------------------------------------------------------------------------------------------
add('frame_iron', 'frame', 'Iron Band', 'A plain smith\'s band.', 300, 'ring', ('#9aa0a8', '#4a4f56'))
add('frame_steel', 'frame', 'Steel Ring', 'Double ring, polished.', 500, 'ring', ('#d8dde4', '#7d858f'))
add('frame_gold', 'frame', 'Gilded', 'A noble\'s gold.', 900, 'ring', ('#f2cf6a', '#9a7426'))
add('frame_dwemer', 'frame', 'Dwemer Gear', 'Brass teeth, still turning.', 1300, 'gear', ('#d9a441', '#6e4c16'), tier=2)
add('frame_dragonbone', 'frame', 'Dragonbone', 'Ribs of a slain wyrm.', 1800, 'bones', ('#ece2c8', '#8a7a5a'), tier=3)
add('frame_daedric', 'frame', 'Daedric Spikes', 'Black and red, sharp.', 2200, 'spikes', ('#2a0d0d', '#c8231b'), tier=4)
add('frame_runes', 'frame', 'Word Wall', 'Dragon script carved in a circle.', 1600, 'runes', ('#c9c2b0', '#5a5246'), tier=3)
add('frame_flames', 'frame', 'Flamecloak', 'A ring of fire.', 2000, 'flames', ('#ffb347', '#d8352a'), tier=4)
add('frame_stars', 'frame', 'Aetherial', 'Stars of the Aetherium.', 3000, 'stars', ('#bfe8ff', '#4a7bd0'), tier=6)

# ---- adornments and gestures (drawn over the avatar) ----------------------------------------------------------------
add('adorn_ears_cat', 'adorn', 'Khajiit Ears', 'Khajiit has ears, if you have coin.', 800, 'ears_cat', ('#c9965a', '#f2c9a0'))
add('adorn_ears_fox', 'adorn', 'Fox Ears', 'Sly and russet.', 800, 'ears_fox', ('#d0662a', '#fff1e0'))
add('adorn_ears_wolf', 'adorn', 'Wolf Ears', 'Grey, alert, a little hungry.', 900, 'ears_wolf', ('#8a8f96', '#d8dce2'))
add('adorn_horns', 'adorn', 'Dremora Horns', 'Curved and black.', 1400, 'horns', ('#1a1414', '#5a2a2a'), tier=2)
add('adorn_antlers', 'adorn', 'Hircine\'s Antlers', 'For the hunt.', 1600, 'antlers', ('#7a5a3a', '#c9a77a'), tier=3)
add('adorn_halo', 'adorn', 'Halo', 'Blessed by the Nine.', 1800, 'halo', ('#fff2b0', '#e0b84a'), tier=3)
add('adorn_crown', 'adorn', 'Jarl\'s Circlet', 'Fit for a throne.', 2500, 'crown', ('#f2cf6a', '#9a7426'), tier=5)
add('adorn_hood', 'adorn', 'Cowl', 'A shadowed hood.', 1000, 'hood', ('#2a2a30', '#14141a'), tier=1)
add('adorn_flowers', 'adorn', 'Flower Crown', 'Mountain flowers and lavender.', 700, 'flowers', ('#b98ae0', '#f0e060'))
add('adorn_thumb', 'adorn', 'Thumbs Up', 'A gesture beside your face.', 300, 'gesture_thumb', ('#f0c9a0', '#8a6a4a'))
add('adorn_wave', 'adorn', 'Wave', 'Hello there, traveller.', 300, 'gesture_wave', ('#f0c9a0', '#8a6a4a'))
add('adorn_vsign', 'adorn', 'V-Sign', 'Victory, or peace.', 300, 'gesture_vsign', ('#f0c9a0', '#8a6a4a'))

# ---- avatar filters --------------------------------------------------------------------------------------------------
add('filter_sepia', 'filter', 'Old Portrait', 'As if painted a century ago.', 400, 'sepia')
add('filter_mono', 'filter', 'Charcoal', 'Black and white.', 400, 'mono')
add('filter_frost', 'filter', 'Frozen', 'Blue and cold.', 600, 'frost')
add('filter_ember', 'filter', 'Firelit', 'Warm, by the forge.', 600, 'ember')
add('filter_nighteye', 'filter', 'Night-Eye', 'Seen with the Khajiit\'s gift.', 900, 'nighteye', tier=2)
add('filter_spectral', 'filter', 'Spectral', 'A ghost of yourself.', 1200, 'spectral', tier=3)
add('filter_soulgem', 'filter', 'Soul Trapped', 'Glowing violet.', 1500, 'soulgem', tier=4)

# ---- badges (cosmetic; faction badges cannot be bought) -------------------------------------------------------------
add('badge_sweetroll', 'badge', 'Sweetroll Lover', 'Someone stole yours once.', 250, 'sweetroll', ('#e0a060',))
add('badge_arrow', 'badge', 'Arrow in the Knee', 'You used to be an adventurer.', 350, 'arrow', ('#c9c2b0',))
add('badge_cheese', 'badge', 'Cheese Hoarder', 'Wheels upon wheels.', 250, 'cheese', ('#f3c650',))
add('badge_mudcrab', 'badge', 'Mudcrab Slayer', 'Fearless before the claws.', 300, 'mudcrab', ('#b8643a',))
add('badge_shout', 'badge', 'Fus Ro Dah', 'Unrelenting force, unrelenting posts.', 900, 'shout', ('#9fd3ff',), tier=2)
add('badge_lute', 'badge', 'Bard at Heart', 'You know the words to Ragnar the Red.', 400, 'lute', ('#d9a441',))

# ---- emoji packs -----------------------------------------------------------------------------------------------------
add('emoji_critters', 'emoji', 'Critters of Skyrim', ':mudcrab: :skeever: :horker: :chicken: :goat: :slaughterfish: in your messages.', 800, 'critters')

# ---- backgrounds (your card and your SkyBook cover) ------------------------------------------------------------------
add('bg_snowfall', 'bg', 'Snowfall', 'Your card in falling snow.', 600, 'snowfall')
add('bg_aurora', 'bg', 'Northern Lights', 'Under the aurora.', 1200, 'aurora', tier=2)
add('bg_ember', 'bg', 'Forge', 'Coals and sparks.', 700, 'ember')
add('bg_dwemer', 'bg', 'Blackreach', 'Glowing mushrooms in the deep.', 1500, 'dwemer', tier=3)
add('bg_sovngarde', 'bg', 'Sovngarde', 'Golden halls beyond the mist.', 3000, 'sovngarde', tier=6)
add('bg_apocrypha', 'bg', 'Apocrypha', 'Endless pages, watching eyes.', 2500, 'apocrypha', tier=5)

# ---- faction wares: anyone may buy; members pay less; each sale raises the faction's fame ---------------------------
FACTIONS = [('companions', 'Companions', '#d9b26a', '#5a4428', 'Jorrvaskr'), ('college', 'College of Winterhold', '#6aa6ff', '#22406e', 'the Arcanaeum'),
            ('thieves', 'Thieves Guild', '#9aa3ad', '#2a2e33', 'the Ragged Flagon'), ('brotherhood', 'Dark Brotherhood', '#c2405a', '#2a0d12', 'the Sanctuary'),
            ('bards', 'Bards College', '#e09ae0', '#4a2a4a', 'the College'), ('legion', 'Imperial Legion', '#e05a4a', '#4a1a14', 'Castle Dour'),
            ('stormcloaks', 'Stormcloaks', '#5a8fe0', '#1a2e50', 'the Palace of the Kings'), ('dawnguard', 'Dawnguard', '#84a5b4', '#2a3a44', 'Fort Dawnguard'),
            ('volkihar', 'Volkihar Court', '#c2405a', '#2a0a14', 'Castle Volkihar'), ('greybeards', 'Greybeards', '#b2bcc5', '#3a4048', 'High Hrothgar'),
            ('vigilants', 'Vigilants of Stendarr', '#dcd4b1', '#5a5440', 'the Hall of the Vigilant'), ('blades', 'Blades', '#b48e4b', '#3a2c14', 'Sky Haven Temple')]
SECRET = {'thieves', 'brotherhood'}
for fid, label, c1, c2, home in FACTIONS:
    m = fid in SECRET
    add(f'fac_{fid}_frame', 'frame', f'{label} Frame', f'Sold at {home}: a ring in the {label}\'s colours.', 900, 'ring', (c1, c2), faction=fid, members=m)
    add(f'fac_{fid}_name', 'name', f'{label} Colours', f'Your name in the {label}\'s colours.', 1100, 'faction', (c1, c2), faction=fid, members=m)

# ---- Tamriel's holidays: sold around each (7 days before to 3 after, by the game's date) ----------------------------
add('s_newlife_badge', 'badge', 'New Life', 'Morning Star 1: a new year.', 300, 'snowflake', ('#dff4ff',), season='newlife')
add('s_newlife_bg', 'bg', 'New Life Fireworks', 'A new year over Solitude.', 900, 'fireworks', season='newlife')
add('s_hearts_frame', 'frame', 'Heart\'s Day Ring', 'Sun\'s Dawn 16: for Polydor and Eloisa.', 800, 'hearts', ('#ff7ab0', '#a02a5a'), season='hearts')
add('s_hearts_heart', 'adorn', 'Heart Hands', 'A heart beside your face.', 500, 'gesture_heart', ('#ff4a7a', '#a02a5a'), season='hearts')
add('s_planting_crown', 'adorn', 'First Planting Garland', 'First Seed 7: new shoots.', 600, 'flowers', ('#8ae08a', '#f0e060'), season='planting')
add('s_midyear_badge', 'badge', 'Mid Year', 'Mid Year 16: the sun at its height.', 400, 'sun', ('#ffd34a',), season='midyear')
add('s_merchants_name', 'name', 'Merchants\' Gold', 'Sun\'s Height 10: everything is for sale, my friend.', 900, 'gold', season='merchants')
add('s_merchants_badge', 'badge', 'Haggler', 'Sun\'s Height 10: the Merchants\' Festival.', 300, 'coin', ('#f2cf6a',), season='merchants')
add('s_harvest_frame', 'frame', 'Harvest Wreath', 'Hearthfire 27: wheat and apples.', 800, 'wreath', ('#d9b04a', '#8a5a1a'), season='harvest')
add('s_witches_hat', 'adorn', 'Witch\'s Hat', 'Frostfall 13: the Witches\' Festival.', 900, 'hat', ('#2a1a3a', '#6a3a8a'), season='witches')
add('s_witches_filter', 'filter', 'Witchlight', 'Green and eerie.', 700, 'witchlight', season='witches')
add('s_saturalia_frame', 'frame', 'Saturalia Holly', 'Evening Star 25: gifts and candles.', 900, 'holly', ('#2a8a3a', '#c8231b'), season='saturalia')
add('s_saturalia_badge', 'badge', 'Saturalia Candle', 'Evening Star 25.', 300, 'candle', ('#ffd34a',), season='saturalia')

# ---- only earned (2.5.0) ----------------------------------------------------------------------------------------------
# ladder:<id> the last step of an achievement, steps:<n> so many steps in all, wins:<n> challenges won, favour:<kind of host>
# a champion's, event:<id> a special event's winner
def earn(unlock, id, kind, name, desc, style, colors=(), how=''):
    add(id, kind, name, desc, 0, style, colors)
    items[-1].update(unlock=unlock, how=how)


ACH = {l['id']: l['name'] for l in json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'achievements.json').read_text(encoding='utf-8'))['ladders']}
EVENTS = {e['id']: e['name'] for e in json.loads((ROOT / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'games.json').read_text(encoding='utf-8'))['events']}
for ladder, name, desc, style, color in (
        ('posts', 'Voice of the Hum', 'A thousand posts, and still not done.', 'quill', '#e8dcc0'), ('likes_got', 'Beloved of Many', 'Three thousand thumbs cannot be wrong.', 'thumb', '#f2cf6a'),
        ('dislikes_got', 'Thick Shell', 'Three hundred dislikes, and here you are.', 'shell', '#7f9a5a'), ('memes', 'Meme Lord', 'The mask that laughs.', 'mask', '#e0a0ff'),
        ('selfies', 'Vanity Itself', 'The mirror has had enough.', 'mirror', '#bfe3ff'), ('photos', 'Glass Eye', 'You see more through it than without.', 'lens', '#8fb8d8'),
        ('shorts', 'Lights, Resonator', 'Forty shorts, and an eye for the light.', 'reel', '#ff6a5a'), ('friends', 'Everyone\'s Friend', 'Fifty of them. Name ten.', 'hands', '#f0b48a'),
        ('spent', 'Bottomless Purse', 'Seventy-five thousand points, gone.', 'purse', '#c98a3a'), ('forged', 'Master Smith', 'Five hundred pieces, each with a mark.', 'anvil', '#aab2bc'),
        ('brewed', 'Master Alchemist', 'Do not ask what is in it.', 'flask', '#7ae08a'), ('enchanted', 'Master Enchanter', 'Two hundred souls put to work.', 'soulgem', '#b07aff'),
        ('cooked', 'Head of the Table', 'Nobody left hungry.', 'pot', '#d07a3a'), ('hunted', 'Master Hunter', 'Hircine nods.', 'bow', '#b48a5a'),
        ('songs', 'Last Encore', 'Eight hundred songs, one of them good.', 'lute', '#ffd76a'), ('arrests', 'The Long Arm', 'Stop right there, all seventy-five of you.', 'shield', '#d8c46a'),
        ('thefts', 'Nothing Up the Sleeve', 'Three hundred things nobody can account for.', 'dagger', '#c0c8d0'), ('books', 'Walking Library', 'Three hundred books, and opinions on all.', 'book', '#9a6ad0'),
        ('dragons', 'Dragon\'s Bane', 'One hundred souls taken.', 'dragon', '#ff8a4a'), ('dungeons', 'Deepest Delver', 'Two hundred and fifty dark places, now quiet.', 'torch', '#ffb84a'),
        ('places', 'Knows the Way', 'Three hundred places, all of them walked to.', 'compass', '#6ac8c0'), ('machines', 'Scrap Lord', 'Two hundred machines that will not start again.', 'cog', '#d9a441'),
        ('locks', 'Every Door', 'Three hundred locks, and no key.', 'key', '#e6d27a'), ('entries', 'Always in the Ring', 'A hundred and twenty challenges entered.', 'flag', '#6aa6ff'),
        ('d_quests', 'Devoted', 'A hundred and twenty days of doing as asked.', 'candle', '#9fe0ff')):
    earn('ladder:' + ladder, 'e_' + ladder, 'badge', name, desc, style, (color,), ACH[ladder])
earn('steps:15', 'e_steps_15', 'frame', 'Copper Deeds', 'The first fifteen steps.', 'ring', ('#d08a5a', '#6a3a1e'))
earn('steps:40', 'e_steps_40', 'frame', 'Quicksilver Deeds', 'Forty steps, and a circle of old words.', 'runes', ('#cfe3ea', '#3a5a6a'))
earn('steps:90', 'e_steps_90', 'frame', 'Ebony Deeds', 'Ninety steps. The teeth are real.', 'gear', ('#8a7ac0', '#1e1a2e'))
earn('steps:160', 'e_steps_160', 'frame', 'Aetherium Deeds', 'A hundred and sixty steps, burning blue.', 'flames', ('#a8f0ff', '#3a6ae0'))
earn('wins:1', 'e_win_1', 'badge', 'Laurel', 'You won one. It counts.', 'laurel', ('#8ac06a',))
earn('wins:5', 'e_win_5', 'frame', 'Winner\'s Wreath', 'Five wins, woven into a ring.', 'wreath', ('#ffe08a', '#5a8a3a'))
earn('wins:10', 'e_win_10', 'badge', 'Undisputed', 'Ten wins. They have stopped being happy for you.', 'crown', ('#ffd34a',))
earn('favour:divine', 'e_favour_divine', 'badge', 'Chosen of the Divines', 'One of the Nine knows your name.', 'star8', ('#fff0b0',))
earn('favour:prince', 'e_favour_prince', 'badge', 'Chosen of a Prince', 'So does something worse.', 'eye', ('#ff5a4a',))
earn('favour:dragon', 'e_favour_dragon', 'badge', 'Dragon\'s Favourite', 'It has decided not to eat you.', 'dragon', ('#9fd3ff',))
for ev, kind, name, desc, style, colors in (
        ('e_selfie', 'frame', 'The Mirror of Skyrim', 'All of Skyrim looked, and liked it.', 'stars', ('#ffc0e0', '#a04a8a')), ('e_meme', 'badge', 'The Jester\'s Cap', 'You made everyone laugh at once.', 'jester', ('#ff7ad0',)),
        ('e_dragon', 'frame', 'Wyrm\'s Rib', 'Still warm.', 'bones', ('#ff9a6a', '#7a2a1a')), ('e_guilds', 'frame', 'War of Banners', 'Your side won.', 'ring', ('#e0483a', '#3a6ae0')),
        ('e_wager', 'adorn', 'The Prince\'s Horns', 'A wager is a wager.', 'horns', ('#8a1a2a', '#ff6a4a')), ('e_hidden', 'badge', 'Seeker', 'You found who did not want to be found.', 'lens', ('#c8ff8a',)),
        ('e_riddle', 'badge', 'The Answer', 'You knew.', 'riddle', ('#8affd0',)), ('e_crabs', 'badge', 'Mudcrab Moon', 'The most mudcrabs in one night.', 'mudcrab', ('#ffd34a',))):
    earn('event:' + ev, 'e_ev_' + ev[2:], kind, name, desc, style, colors, EVENTS[ev])

SEASONS = {'newlife': ['New Life Festival', 0, 1], 'hearts': ["Heart's Day", 1, 16], 'planting': ['First Planting', 2, 7],
           'midyear': ['Mid Year Celebration', 5, 16], 'merchants': ["Merchants' Festival", 6, 10], 'harvest': ["Harvest's End", 8, 27],
           'witches': ["Witches' Festival", 9, 13], 'saturalia': ['Saturalia', 11, 25]}

doc = {'version': 1, 'note': 'Flare, the points shop. Written by tools/flare/make_catalog.py; prices in Flare points.',
       'pointsPerRenown': 25, 'pointsPerPost': 5, 'startPoints': 1000, 'memberDiscount': 20,
       'factions': {fid: {'label': label, 'color': c1, 'home': home} for fid, label, c1, c2, home in FACTIONS},
       'seasons': {k: {'name': v[0], 'month': v[1], 'day': v[2]} for k, v in SEASONS.items()}, 'items': items}
assert len({i['id'] for i in items}) == len(items)
OUT.parent.mkdir(parents=True, exist_ok=True)
OUT.write_text(json.dumps(doc, indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
print('wrote', OUT.relative_to(ROOT), len(items), 'items')
