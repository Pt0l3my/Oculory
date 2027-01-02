#!/usr/bin/env python3
"""Quests, special events and challenges (2.9.8): writes dist/SKSE/Plugins/Oculory/games.json, which may be edited by hand.

2.9.8 Overhaul: ZERO player-only ('only: "you"') quests or events! Every single quest, special event, and challenge is
100% shared and genuinely executable by BOTH NPCs and the Player.
- quest types:
  - "" (default): individual target n of stat
  - "two": individual dual requirement (n of stat AND m of stat2)
  - "either": individual dual-choice target (n of stat OR m of stat2 — e.g. 1 mudcrab photo OR 10 mudcrab emojis)
  - "all": province-wide shared goal (n total of stat across Skyrim)
  - "all_either": province-wide dual-choice goal (n of stat OR m of stat2 across Skyrim)
  - "rivals": two-god competition ({a} does stat, {b} does stat2)
- challenge: landmark=True rotates weekly across 12 curated peaceful, zero-combat Skyrim landmarks.
Run: python3 tools/games/make_games.py [--check]"""
import json, pathlib, sys

OUT = pathlib.Path(__file__).resolve().parents[2] / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'games.json'
Q, X, C = [], [], []

def quest(id, name, what, every, stat, n, points, gods='', needs='', only='', type='', stat2='', m=0):
    q = dict(id=id, name=name, what=what, every=every, stat=stat, n=n, points=points, renown=2 if every == 'day' else 10,
             gods=[g.strip() for g in gods.split(',') if g.strip()], needs=needs.split(), only=only)
    if type: q.update(type=type)
    if stat2: q.update(stat2=stat2, m=m)
    Q.append(q)

def event(id, name, what, type, hours, points, gods='', needs='', stat='', n=0, medium='', only=''):
    X.append(dict(id=id, name=name, what=what, type=type, hours=hours, points=points, renown=10,
                  gods=[g.strip() for g in gods.split(',') if g.strip()], needs=needs.split(), stat=stat, n=n, medium=medium, only=only))

def challenge(id, name, what, every, medium, judge, gods='', dragons=False, needs='', landmark=False):
    c = dict(id=id, name=name, what=what, every=every, medium=medium, judge=judge,
             points=300 if every == 'day' else 1000, renown=5 if every == 'day' else 12,
             gods=[g.strip() for g in gods.split(',') if g.strip()], dragons=dragons, needs=needs.split())
    if landmark: c['landmark'] = True
    C.append(c)

# ---- quests of the day: 60 (100% shared NPC + Player, zero only='you') ----------------------------------------------
quest('likes', 'Well Liked', 'collect {n} likes', 'day', 'likes_got', 3, 150, 'Dibella, Mara, Clavicus Vile', 'wcReactions')
quest('kindness', 'Generous Soul', 'like {n} posts of other people', 'day', 'likes_given', 4, 100, 'Mara, Stendarr, Meridia', 'wcReactions')
quest('talk', 'Say Something', 'write {n} posts', 'day', 'posts', 3, 100, 'Talos, Julianos, Sheogorath')
quest('answers', 'Good Manners', 'answer {n} posts of other people', 'day', 'replies', 3, 120, 'Mara, Julianos, Azura')
quest('hyped', 'Burning Bright', 'have somebody hype a post of yours', 'day', 'boosts_got', 1, 200, 'Mehrunes Dagon, Talos, Meridia', 'wcReactions wcFlare')
quest('hype', 'Fan the Flame', 'hype a post you really like', 'day', 'hype_given', 1, 100, 'Mehrunes Dagon, Sanguine, Meridia', 'wcReactions wcFlare')
quest('friend', 'A New Face', 'make a friend on SkyBook', 'day', 'friends_made', 1, 180, 'Mara, Sanguine, Mephala', 'sbFriends')
quest('ask', 'First Step', 'send somebody a friend request', 'day', 'requests', 1, 100, 'Mara, Kynareth, Mephala', 'sbFriends')
quest('selfie', 'Say Cheese', 'post a selfie', 'day', 'selfies', 1, 130, 'Dibella, Sheogorath, Vaermina', 'wcSelfies')
quest('photo', 'What the Eye Saw', 'post a photo of something other than yourself', 'day', 'photos', 1, 130, 'Kynareth, Hermaeus Mora, Azura', 'wcSelfies wcPhotos')
quest('gallery', 'Picture Perfect', 'get {n} likes on your pictures', 'day', 'pic_likes', 2, 180, 'Dibella, Meridia, Azura', 'wcReactions')
quest('meme', 'Court Jester', 'post a meme', 'day', 'memes', 1, 120, 'Sheogorath, Sanguine, Clavicus Vile', 'wcPictures')
quest('whispers', 'Between Us', 'whisper {n} times', 'day', 'whispers', 3, 100, 'Mephala, Nocturnal, Boethiah')
quest('faces', 'Without Words', 'answer {n} post with nothing but emojis', 'day', 'emojis', 1, 100, 'Peryite, Sheogorath, Sanguine', 'wcEmoji')
quest('crabs', 'Claws Out', 'post {n} mudcrab photo (dead or alive) or {m} mudcrab emojis', 'day', 'crab_photos', 1, 120, 'Sheogorath, Hircine, Peryite', 'wcEmoji', type='either', stat2='crab_emojis', m=10)
quest('wanted', 'Wanted', 'ask the market for something (WTB)', 'day', 'wanted', 1, 100, 'Zenithar, Clavicus Vile, Malacath')
quest('helpful', 'At Your Service', 'answer somebody who asks for goods or work', 'day', 'answers', 1, 150, 'Zenithar, Stendarr, Arkay', 'dlOn')
quest('deal', 'Shake On It', 'close a deal', 'day', 'deals', 1, 160, 'Zenithar, Clavicus Vile, Mephala', 'dlOn')
quest('sales', 'Open for Business', 'sell {n} things', 'day', 'sold', 3, 150, 'Zenithar, Clavicus Vile')
quest('earnings', 'Honest Coin', 'earn {n} gold', 'day', 'gold', 120, 150, 'Zenithar, Malacath, Arkay', 'ecOn')
quest('party', 'In Good Company', 'write {n} lines in party chat', 'day', 'party_lines', 2, 120, 'Sanguine, Talos, Hircine', 'ptParty')
quest('guild', 'Among Our Own', 'write {n} lines in your faction\'s chat', 'day', 'faction_lines', 3, 120, 'Malacath, Talos, Molag Bal', 'ptParty')
quest('shopping', 'Treat Yourself', 'buy something in the Flare shop', 'day', 'items', 1, 120, 'Dibella, Clavicus Vile, Sanguine', 'wcFlare')
quest('crowd', 'Draw a Crowd', 'write a post that gets five reactions', 'day', 'crowds', 1, 200, 'Talos, Sheogorath, Azura', 'wcReactions')
quest('short', 'Lights, Resonator', 'put a short on SkyTube', 'day', 'shorts', 1, 200, 'Dibella, Sheogorath, Meridia', 'wcShorts')
quest('views', 'Seen', 'have your shorts watched {n} times', 'day', 'views_all', 8, 150, 'Hermaeus Mora, Meridia, Azura', 'wcShorts')
quest('spell', 'A New Trick', 'learn a spell (from a tome or a tutor)', 'day', 'spells', 1, 150, 'Julianos, Hermaeus Mora, Azura')
quest('teacher', 'Never Too Old', 'take a lesson or training session', 'day', 'trained', 1, 140, 'Julianos, Talos, Boethiah')
quest('enter', 'Be in It', 'enter one of the challenges', 'day', 'entries', 1, 130, 'Boethiah, Sheogorath, Dibella', 'chOn')

# 2.9.8: 16 brand-new shared daily quest archetypes (100% NPC + Player, lore-matched to best-fitting gods)
quest('meme_vip', 'Brush With Fame', 'post a meme with a Jarl, guild leader, or legend where both of you are visible', 'day', 'meme_vip', 1, 200, 'Sheogorath, Sanguine, Clavicus Vile, Mephala, Nocturnal', 'wcPictures')
quest('fitness', 'Earned in Sweat', 'remove torso armor and post a training results photo showing abs, legs, or glutes', 'day', 'fitness_shot', 1, 180, 'Dibella, Hircine, Malacath, Boethiah, Kynareth, Sanguine', 'wcSelfies')
quest('craft_shot', 'Fresh From the Bench', 'forge, cook, or distill/brew an item and post a photo or Phantasm shot of it', 'day', 'craft_showcase', 1, 170, 'Zenithar, Malacath, Peryite, Sanguine, Mara, Julianos', 'wcPictures')
quest('teach_spell', 'Pass the Torch', 'teach a spell to someone', 'day', 'spells_taught', 1, 180, 'Julianos, Hermaeus Mora, Azura, Meridia')
quest('group_shot', 'Squad Shot', 'post a photo or selfie with two or more people in frame', 'day', 'group_photo', 1, 160, 'Mara, Dibella, Sanguine, Talos, Stendarr', 'wcSelfies')
quest('sky_shot', 'Skywatcher', 'post a photo of the aurora, twin moons, sunrise, or sunset', 'day', 'sky_shot', 1, 160, 'Azura, Kynareth, Akatosh, Meridia', 'wcSelfies wcPhotos')
quest('show_phone', 'Show and Tell', 'show something on your resonator to someone in person', 'day', 'show_phone', 1, 150, 'Dibella, Sanguine, Sheogorath, Clavicus Vile, Azura')
quest('haggle', 'Master Haggler', 'win a haggle on a trade offer', 'day', 'haggles_won', 1, 160, 'Clavicus Vile, Zenithar, Nocturnal, Mephala', 'dlOn')
quest('store_order', 'Support Local Stores', 'order an item from a merchant storefront', 'day', 'store_orders', 1, 150, 'Zenithar, Clavicus Vile, Mara, Talos', 'ecOn')
quest('commission', 'Commission a Craftsman', 'order a crafted item or service from a craftsman', 'day', 'craft_ordered', 1, 160, 'Zenithar, Malacath, Julianos, Boethiah', 'ecOn')
quest('lfm_help', 'LFM Helper', 'complete a task or bounty from the LFM channel', 'day', 'lfm_done', 1, 180, 'Stendarr, Talos, Mara, Zenithar, Hircine')
quest('meeting', 'Keep Your Word', 'schedule and attend an in-person meeting', 'day', 'meetings_kept', 1, 170, 'Mara, Azura, Stendarr, Clavicus Vile, Mephala')
quest('wall_post', 'Friendly Neighbour', 'write on someone\'s SkyBook wall', 'day', 'wall_posts', 1, 120, 'Mara, Dibella, Sanguine, Mephala, Sheogorath')
quest('tube_critic', 'SkyTube Critic', 'comment on or react to {n} SkyTube shorts', 'day', 'tube_engage', 2, 130, 'Dibella, Sheogorath, Sanguine, Azura, Vaermina', 'wcShorts')
quest('guild_pillar', 'Guild Pillar', 'contribute gold or supplies to your faction hall', 'day', 'guild_contrib', 1, 160, 'Talos, Stendarr, Malacath, Boethiah, Zenithar, Jyggalag', 'ptParty')
quest('herald', 'Herald of the Hum', 'share {n} Oculory link to a post, short, store, or quest in chat', 'day', 'link_shares', 1, 120, 'Hermaeus Mora, Mephala, Azura, Julianos, Nocturnal')

# Shared combos, community goals (rebalanced!), and god rivalries
quest('d_kind_two', 'Good Company', 'like {n} posts and answer {m}', 'day', 'likes_given', 3, 150, 'Mara, Azura, Stendarr', 'wcReactions', type='two', stat2='replies', m=2)
quest('d_shot_two', 'Proof', 'post a selfie, and get {m} likes on your pictures', 'day', 'selfies', 1, 200, 'Dibella, Meridia, Clavicus Vile', 'wcSelfies wcReactions', type='two', stat2='pic_likes', m=2)
quest('d_deal_two', 'Buy Low, Sell High', 'ask the market for something and sell {m} things', 'day', 'wanted', 1, 170, 'Zenithar, Clavicus Vile, Nocturnal', 'ecOn', type='two', stat2='sold', m=2)
quest('d_word_two', 'In Public and in Private', 'write {n} posts and whisper {m} times', 'day', 'posts', 2, 120, 'Mephala, Boethiah, Nocturnal', type='two', stat2='whispers', m=2)
quest('d_social_two', 'Out and About', 'write on a SkyBook wall and share {m} Oculory link', 'day', 'wall_posts', 1, 160, 'Mara, Sanguine, Azura', type='two', stat2='link_shares', m=1)
quest('d_trade_two', 'Patron of Craft', 'order from a storefront and win {m} haggle', 'day', 'store_orders', 1, 190, 'Zenithar, Clavicus Vile, Nocturnal', 'dlOn ecOn', type='two', stat2='haggles_won', m=1)
quest('d_all_likes', 'A Warm Day', 'give {n} likes, all of Skyrim together', 'day', 'likes_given', 18, 130, 'Mara, Azura, Kynareth', 'wcReactions', type='all')
quest('d_all_posts', 'Make Some Noise', 'write {n} posts, all of Skyrim together', 'day', 'posts', 20, 120, 'Sheogorath, Talos, Sanguine', type='all')
quest('d_all_sold', 'Empty Shelves', 'sell {n} things, all of Skyrim together', 'day', 'sold', 15, 140, 'Zenithar, Clavicus Vile, Malacath', 'ecOn', type='all')
quest('d_side_loud', 'Loud or Kind', 'take a side: write posts for {a}, or like other people\'s for {b}', 'day', 'posts', 12, 180, 'Boethiah, Mehrunes Dagon, Malacath', 'wcReactions', type='rivals', stat2='likes_given', m=16)
quest('d_side_face', 'Faces or Places', 'take a side: post selfies for {a}, or photos of anything else for {b}', 'day', 'selfies', 4, 180, 'Dibella, Clavicus Vile, Vaermina', 'wcSelfies wcPhotos', type='rivals', stat2='photos', m=4)
quest('d_side_say', 'Out Loud or Under the Breath', 'take a side: answer posts for {a}, or whisper for {b}', 'day', 'replies', 12, 170, 'Mephala, Nocturnal, Molag Bal', type='rivals', stat2='whispers', m=6)
quest('d_side_trade', 'Give or Take', 'take a side: sell things for {a}, or ask the market for things for {b}', 'day', 'sold', 15, 180, 'Zenithar, Clavicus Vile, Peryite', 'ecOn', type='rivals', stat2='wanted', m=4)
quest('d_side_craft', 'Sweat or Steel', 'take a side: post training photos for {a}, or crafted item showcases for {b}', 'day', 'fitness_shot', 3, 190, 'Hircine, Dibella, Zenithar, Malacath', 'wcSelfies wcPictures', type='rivals', stat2='craft_showcase', m=3)
quest('d_all_shares', 'Spread the Word', 'share {n} Oculory links, all of Skyrim together', 'day', 'link_shares', 6, 140, 'Hermaeus Mora, Azura, Mephala', type='all')

# ---- quests of the week: 45 (100% shared NPC + Player, zero only='you') ---------------------------------------------
quest('w_likes', 'Darling of the Hum', 'collect {n} likes', 'week', 'likes_got', 10, 800, 'Dibella, Clavicus Vile, Azura', 'wcReactions')
quest('w_hype', 'Bonfire', 'be hyped {n} times', 'week', 'boosts_got', 2, 900, 'Mehrunes Dagon, Talos, Meridia', 'wcReactions wcFlare')
quest('w_posts', 'Never Silent', 'write {n} posts', 'week', 'posts', 8, 600, 'Talos, Sheogorath, Julianos')
quest('w_friends', 'Everybody\'s Friend', 'make {n} friends', 'week', 'friends_made', 3, 800, 'Mara, Sanguine, Mephala', 'sbFriends')
quest('w_sales', 'Market Leader', 'sell {n} things', 'week', 'sold', 12, 700, 'Zenithar, Clavicus Vile, Malacath', 'ecOn')
quest('w_gold', 'Heavy Purse', 'earn {n} gold', 'week', 'gold', 700, 700, 'Zenithar, Clavicus Vile, Arkay', 'ecOn')
quest('w_selfies', 'A Week of Faces', 'post {n} selfies', 'week', 'selfies', 3, 700, 'Dibella, Vaermina, Sheogorath', 'wcSelfies')
quest('w_photos', 'Chronicler of the North', 'post {n} photos of Skyrim', 'week', 'photos', 4, 750, 'Kynareth, Azura, Hermaeus Mora', 'wcSelfies wcPhotos')
quest('w_memes', 'Crown of Fools', 'post {n} memes', 'week', 'memes', 4, 750, 'Sheogorath, Sanguine, Clavicus Vile', 'wcPictures')
quest('w_whispers', 'Web of Secrets', 'whisper {n} times', 'week', 'whispers', 12, 700, 'Mephala, Nocturnal, Boethiah')
quest('w_guild', 'Voice of the Hall', 'write {n} lines in your faction\'s chat', 'week', 'faction_lines', 10, 700, 'Talos, Malacath, Stendarr', 'ptParty')
quest('w_wanted', 'Always Shopping', 'post {n} market requests (WTB)', 'week', 'wanted', 4, 700, 'Zenithar, Clavicus Vile, Nocturnal')
quest('w_helpful', 'Reliable Hand', 'answer {n} requests for goods or work', 'week', 'answers', 4, 800, 'Zenithar, Stendarr, Mara', 'dlOn')
quest('w_crowds', 'Talk of Skyrim', 'write {n} posts that get five reactions', 'week', 'crowds', 2, 900, 'Talos, Azura, Boethiah', 'wcReactions')
quest('w_deals', 'Word Is Bond', 'close {n} deals', 'week', 'deals', 3, 800, 'Zenithar, Stendarr, Clavicus Vile', 'dlOn')
quest('w_shorts', 'The Director', 'put {n} shorts on SkyTube', 'week', 'shorts', 3, 900, 'Dibella, Sheogorath, Hermaeus Mora', 'wcShorts')
quest('w_views', 'Must See', 'have your shorts watched {n} times', 'week', 'views_all', 60, 900, 'Meridia, Azura, Hermaeus Mora', 'wcShorts')
quest('w_party', 'Follow Me', 'lead a full party', 'week', 'led_days', 1, 900, 'Talos, Malacath, Boethiah', 'ptParty')
quest('w_entries', 'Always in It', 'enter {n} challenges', 'week', 'entries', 4, 850, 'Boethiah, Sheogorath, Dibella', 'chOn')
quest('w_daily', 'Every Day Counts', 'finish {n} quests of the day', 'week', 'd_quests', 3, 900, 'Peryite, Jyggalag, Zenithar')
quest('w_spells', 'Arcane Scholar', 'learn {n} spells (from tomes or tutors)', 'week', 'spells', 3, 850, 'Julianos, Hermaeus Mora, Azura')
quest('w_trained', 'Dedicated Pupil', 'complete {n} training sessions or lessons', 'week', 'trained', 3, 800, 'Julianos, Talos, Boethiah')

# 2.9.8: Weekly variants of the new shared archetypes + dual-target Weekly Mudcrab Count!
quest('w_all_crabs', 'The Great Crab Count', 'post {n} mudcrab photos (dead or alive) or {m} mudcrab emojis, all of Skyrim together', 'week', 'crab_photos', 3, 750, 'Sheogorath, Peryite, Hircine', 'wcEmoji', type='all_either', stat2='crab_emojis', m=50)
quest('w_meme_vip', 'Toast of the Court', 'post {n} memes with Jarls, guild leaders, or legends where both of you are visible', 'week', 'meme_vip', 2, 950, 'Sheogorath, Sanguine, Clavicus Vile, Mephala', 'wcPictures')
quest('w_fitness', 'Forged in Iron', 'remove torso armor and post {n} training results photos showing abs, legs, or glutes', 'week', 'fitness_shot', 3, 900, 'Dibella, Hircine, Malacath, Boethiah, Kynareth', 'wcSelfies')
quest('w_craft_shot', 'Master Artisan\'s Gallery', 'forge, cook, or distill/brew and post {n} photos or Phantasm shots of your creations', 'week', 'craft_showcase', 3, 850, 'Zenithar, Malacath, Peryite, Sanguine, Mara, Julianos', 'wcPictures')
quest('w_teach_spell', 'Arch-Tutor', 'teach {n} spells to others', 'week', 'spells_taught', 3, 950, 'Julianos, Hermaeus Mora, Azura, Meridia')
quest('w_group_shot', 'Circle of Friends', 'post {n} group photos or selfies with two or more people', 'week', 'group_photo', 3, 850, 'Mara, Dibella, Sanguine, Talos, Stendarr', 'wcSelfies')
quest('w_sky_shot', 'Chasing the Aurora', 'post {n} photos of the aurora, moons, sunrise, or sunset', 'week', 'sky_shot', 3, 850, 'Azura, Kynareth, Akatosh, Meridia', 'wcSelfies wcPhotos')
quest('w_show_phone', 'Look at This', 'show your resonator screen to others in person {n} times', 'week', 'show_phone', 3, 800, 'Dibella, Sanguine, Sheogorath, Clavicus Vile')
quest('w_haggle', 'Silver-Tongued Merchant', 'win {n} haggles on trade deals', 'week', 'haggles_won', 3, 850, 'Clavicus Vile, Zenithar, Nocturnal, Mephala', 'dlOn')
quest('w_store_order', 'Best Customer', 'order {n} items from merchant storefronts', 'week', 'store_orders', 3, 800, 'Zenithar, Clavicus Vile, Mara, Talos', 'ecOn')
quest('w_commission', 'Patron of the Guilds', 'commission {n} crafted items or services', 'week', 'craft_ordered', 3, 850, 'Zenithar, Malacath, Julianos, Boethiah', 'ecOn')
quest('w_lfm_help', 'Hero for Hire', 'complete {n} LFM tasks or bounties', 'week', 'lfm_done', 3, 950, 'Stendarr, Talos, Mara, Hircine, Zenithar')
quest('w_meeting', 'Always on Time', 'schedule and attend {n} in-person meetings', 'week', 'meetings_kept', 3, 850, 'Mara, Azura, Stendarr, Clavicus Vile')
quest('w_wall_post', 'Town Crier', 'write on {n} people\'s SkyBook walls', 'week', 'wall_posts', 5, 750, 'Mara, Dibella, Sanguine, Mephala')
quest('w_tube_critic', 'Front Row Critic', 'comment on or react to {n} SkyTube shorts', 'week', 'tube_engage', 8, 750, 'Dibella, Sheogorath, Sanguine, Vaermina', 'wcShorts')
quest('w_guild_pillar', 'Pillar of the Order', 'contribute to your faction hall {n} times', 'week', 'guild_contrib', 3, 850, 'Talos, Stendarr, Malacath, Jyggalag, Zenithar', 'ptParty')
quest('w_herald', 'The Great Networker', 'share {n} Oculory links in chat', 'week', 'link_shares', 5, 750, 'Hermaeus Mora, Mephala, Azura, Julianos')

# Weekly combos, province-wide goals, and rivalries
quest('w_name_two', 'Seen and Heard', 'write {n} posts and collect {m} likes', 'week', 'posts', 6, 850, 'Talos, Meridia, Azura', 'wcReactions', type='two', stat2='likes_got', m=6)
quest('w_studio_two', 'Before and Behind the Lens', 'post {n} selfies and {m} photos of anything else', 'week', 'selfies', 2, 850, 'Dibella, Kynareth, Hermaeus Mora', 'wcSelfies wcPhotos', type='two', stat2='photos', m=2)
quest('w_all_likes', 'The Kindest Week', 'give {n} likes, all of Skyrim together', 'week', 'likes_given', 120, 700, 'Mara, Azura, Stendarr', 'wcReactions', type='all')
quest('w_all_deals', 'A Handshake a Minute', 'close {n} deals, all of Skyrim together', 'week', 'deals', 18, 750, 'Zenithar, Clavicus Vile, Mephala', 'dlOn', type='all')
quest('w_all_sold', 'Grand Bazaar', 'sell {n} things, all of Skyrim together', 'week', 'sold', 80, 750, 'Zenithar, Clavicus Vile, Malacath', 'ecOn', type='all')
quest('w_all_posts', 'Voice of the Province', 'write {n} posts, all of Skyrim together', 'week', 'posts', 100, 700, 'Talos, Sheogorath, Julianos', type='all')
quest('w_all_photos', 'Skyrim in Pictures', 'post {n} photos, all of Skyrim together', 'week', 'photos', 20, 800, 'Kynareth, Azura, Dibella', 'wcSelfies wcPhotos', type='all')
quest('w_side_war', 'Words or Pictures', 'take a side: write posts for {a}, or put up memes, for {b}', 'week', 'posts', 60, 900, 'Julianos, Boethiah, Hermaeus Mora', 'wcPictures', type='rivals', stat2='memes', m=8)
quest('w_side_hype', 'Fire or Gold', 'take a side: hype posts for {a}, or earn gold for {b}', 'week', 'hype_given', 10, 900, 'Mehrunes Dagon, Talos, Meridia', 'wcReactions wcFlare ecOn', type='rivals', stat2='gold', m=2000)

# ---- special events: 10 (100% shared NPC + Player, zero only='you') -------------------------------------------------
event('e_selfie', 'The Mirror of Skyrim', 'the best selfie, and the crowd alone decides', 'contest', 36, 1200, 'Dibella, Clavicus Vile, Azura', 'wcReactions', medium='selfie')
event('e_meme', 'The Fool\'s Crown', 'the best meme, and the crowd alone decides', 'contest', 36, 1200, 'Sheogorath, Sanguine, Mephala', 'wcReactions wcPictures', medium='meme')
event('e_craft', 'The Grand Exposition', 'the first to post {n} crafted, cooked, or brewed item showcases wins', 'race', 48, 1400, 'Zenithar, Malacath, Julianos, Peryite', 'wcPictures', 'craft_showcase', 3)
event('e_double', 'The Day the Hum Paid Twice', 'every Flare point earned counts twice', 'double', 24, 0, 'Clavicus Vile, Zenithar, Sanguine', 'wcFlare')
event('e_guilds', 'The War of Banners', 'two factions, and whoever collects more likes', 'guilds', 48, 800, 'Boethiah, Talos, Malacath', 'wcReactions wcFlare')
event('e_sale', 'The Night Market', 'everything in the Flare shop for a third less', 'sale', 24, 0, 'Zenithar, Clavicus Vile, Nocturnal', 'wcFlare')
event('e_wager', 'A Prince\'s Wager', 'the first to collect {n} dislikes wins, for the Prince has wagered that nobody dares', 'race', 36, 1200, 'Boethiah, Molag Bal, Clavicus Vile, Sheogorath', 'wcReactions', 'dislikes_got', 4)
event('e_hidden', 'Hide and Seek', 'somebody has gone into hiding, and whoever stands before them first wins', 'hidden', 48, 1500, 'Nocturnal, Mephala, Hircine', '')
event('e_riddle', 'The Riddle of the Hum', 'the first right answer to a riddle wins', 'riddle', 24, 1000, 'Hermaeus Mora, Julianos, Azura', '')
event('e_crabs', 'The Mudcrab Moon', 'whoever posts the most mudcrab photos or mudcrab emojis by the end wins', 'most', 24, 1000, 'Sheogorath, Peryite, Hircine', 'wcEmoji', 'crabs', 0)

# ---- challenges of the day: 73 --------------------------------------------------------------------------------------
P = 'wcPictures'
challenge('meme', 'Meme of the Day', 'one meme each, on the theme', 'day', 'meme', 'the funniest picture and caption together', 'Sheogorath, Sanguine, Mephala', True, P)
challenge('dark_meme', 'Too Soon', 'the meme you should not have made', 'day', 'meme', 'the darkest joke that still makes one laugh', 'Namira, Vaermina, Boethiah', True, P)
challenge('work_meme', 'Another Day at Work', 'a meme about your trade or your master', 'day', 'meme', 'the truest one: anyone of that trade should wince', 'Zenithar, Malacath, Arkay', False, P)
challenge('c_vip_meme', 'With the High and Mighty', 'a meme with a Jarl, guild leader, or Skyrim celebrity where both of you are visible', 'day', 'meme', 'the sheer nerve and comic timing of getting both faces in frame', 'Sheogorath, Sanguine, Clavicus Vile, Mephala', True, P)
challenge('c_fitness', 'Training Results', 'remove torso armor and post a training results photo showing abs, legs, or glutes', 'day', 'selfie', 'athletic dedication, pose, and confidence', 'Dibella, Hircine, Malacath, Boethiah, Kynareth', False)
challenge('c_craft_shot', 'Look What I Made', 'a photo or Phantasm studio shot of something you forged, cooked, or brewed', 'day', 'photo', 'craftsmanship, appetite appeal, and presentation', 'Zenithar, Malacath, Peryite, Sanguine, Mara', False, P)
challenge('selfie', 'Selfie of the Day', 'one selfie each', 'day', 'selfie', 'the picture one looks at twice', 'Dibella, Azura, Meridia')
challenge('ugly_selfie', 'The Ugliest Selfie', 'the worst selfie you have, and no excuses', 'day', 'selfie', 'how badly it went, and how little they mind', 'Namira, Sheogorath, Malacath', True)
challenge('outfit', 'Best Dressed', 'show what you are wearing', 'day', 'selfie', 'the clothes, how they are worn, and whether they suit the place', 'Dibella, Clavicus Vile, Sanguine')
challenge('hero', 'Hero for a Day', 'a selfie that makes you look like a hero', 'day', 'selfie', 'how heroic it looks, or how hard it tries', 'Talos, Boethiah, Meridia', True)
challenge('view', 'The Best View', 'a photo of the finest view you have seen', 'day', 'photo', 'the place, the light and the patience it took', 'Kynareth, Azura, Akatosh', True)
challenge('odd_photo', 'What Am I Looking At', 'the strangest photo you have taken', 'day', 'photo', 'the picture that raises the most questions', 'Hermaeus Mora, Sheogorath, Vaermina', True)
challenge('caption', 'Put Words to It', 'the best caption for the picture above', 'day', 'caption', 'the caption that makes the picture funnier than it was', 'Sheogorath, Mephala, Dibella', True, P)
challenge('insult', 'The Finest Insult', 'insult somebody here, with style', 'day', 'words', 'wit over filth: it should sting and be worth stealing', 'Malacath, Boethiah, Mehrunes Dagon', True)
challenge('pickup', 'The Worst Pickup Line', 'the worst line anybody ever tried on you, or you on them', 'day', 'words', 'how hard one has to look away', 'Sanguine, Dibella, Mara')
challenge('tale', 'The Tallest Tale', 'something that certainly happened to you', 'day', 'words', 'the biggest lie told with the straightest face', 'Clavicus Vile, Sheogorath, Mephala', True)
challenge('ad', 'Sell Me This', 'sell the worst thing you own', 'day', 'words', 'whether one would really buy it', 'Zenithar, Clavicus Vile, Nocturnal')
challenge('review', 'One Star', 'review an inn, a shop or a road in Skyrim', 'day', 'words', 'the review that makes one want to go and see for oneself, or never', 'Sanguine, Zenithar, Peryite')
challenge('verse', 'Two Lines', 'a verse of two lines that rhyme', 'day', 'words', 'the rhyme, the sense and the nerve', 'Dibella, Azura, Julianos')
challenge('excuse', 'I Can Explain', 'the best excuse for being late', 'day', 'words', 'an excuse nobody can check and everybody wants to believe', 'Sheogorath, Akatosh, Nocturnal')
challenge('nice', 'Something Nice', 'an honest compliment to somebody you cannot stand', 'day', 'words', 'how much it cost them to write', 'Mara, Stendarr, Azura')
challenge('advice', 'Bad Advice', 'the worst advice you can give a traveller', 'day', 'words', 'advice that sounds right until one thinks', 'Mephala, Boethiah, Clavicus Vile', True)
challenge('horror', 'Lights Out', 'a tale of horror in a single sentence', 'day', 'words', 'the chill down the back', 'Vaermina, Namira, Molag Bal', True)
challenge('roast', 'Roast the Host', 'mock the one who set this. Go on', 'day', 'words', 'nerve and wit; flattery loses', 'Sheogorath, Boethiah, Malacath', True)
challenge('confess', 'Confession', 'confess something small you have never told anyone', 'day', 'words', 'the smaller the sin and the greater the shame, the better', 'Stendarr, Mephala, Mara')
challenge('prophecy', 'It Is Foretold', 'a prophecy about somebody in the channel', 'day', 'words', 'how grand it sounds and how small it is', 'Azura, Hermaeus Mora, Akatosh', True)
challenge('toast', 'Raise Your Cup', 'a toast to anyone or anything', 'day', 'words', 'whether one would drink to it', 'Sanguine, Talos, Mara', True)
challenge('epitaph', 'Here Lies', 'the words for your own gravestone', 'day', 'words', 'the stone people would walk a day to read', 'Arkay, Namira, Sheogorath', True)
challenge('sign', 'Mind the Bear', 'a warning sign Skyrim badly needs', 'day', 'words', 'the sign that tells one what must have happened', 'Stendarr, Hircine, Peryite')
challenge('recipe', 'Do Not Eat This', 'a recipe that should be against the law', 'day', 'words', 'the dish one can taste while reading', 'Namira, Peryite, Sheogorath')
challenge('name', 'Name It', 'the best name for a tavern, a horse or a sword', 'day', 'words', 'the name that is a story already', 'Sanguine, Hircine, Dibella', True)
challenge('boast', 'I, Alone', 'the greatest boast in the fewest words', 'day', 'words', 'size against length', 'Talos, Mehrunes Dagon, Malacath', True)
challenge('sorry', 'Sorry, Not Sorry', 'an apology you do not mean', 'day', 'words', 'how thin the sorry is spread', 'Stendarr, Boethiah, Clavicus Vile')
challenge('theory', 'They Do Not Want You to Know', 'a conspiracy that explains everything', 'day', 'words', 'how well it holds together, and how mad it is', 'Mephala, Hermaeus Mora, Nocturnal', True)
challenge('curse', 'Mild Curses', 'curse somebody politely, in the smallest way', 'day', 'words', 'a curse one would not wish on a friend and would laugh at', 'Molag Bal, Peryite, Sheogorath')
challenge('lost', 'Lost and Found', 'a notice about something lost or found', 'day', 'words', 'the thing itself, and what it says about its owner', 'Nocturnal, Kynareth, Julianos')
challenge('question', 'The Unanswerable', 'a question nobody in Tamriel can answer', 'day', 'words', 'the question that keeps one awake', 'Hermaeus Mora, Julianos, Vaermina', True)
challenge('overheard', 'Overheard', 'something you overheard and should not have', 'day', 'words', 'the line that makes one want the rest', 'Mephala, Nocturnal, Sanguine')

challenge('cap_dark', 'It Is Not What It Looks Like', 'explain the picture above as if you had been caught', 'day', 'caption', 'the excuse that makes the picture worse', 'Vaermina, Nocturnal, Boethiah', True, P)
challenge('cap_sell', 'As Seen Above', 'sell what is in the picture above', 'day', 'caption', 'whether one would pay for it', 'Zenithar, Clavicus Vile, Peryite', False, P)
challenge('cap_news', 'Read All About It', 'the headline that belongs to the picture above', 'day', 'caption', 'the headline one would stop walking for', 'Mephala, Hermaeus Mora, Azura', True, P)
challenge('cap_last', 'Famous Last Words', 'what was said right before the picture above', 'day', 'caption', 'how sure of themselves they sound', 'Arkay, Sheogorath, Namira', True, P)
challenge('morning_meme', 'Before Breakfast', 'a meme about mornings', 'day', 'meme', 'whether everybody who has ever got up nods', 'Sanguine, Vaermina, Sheogorath', True, P)
challenge('hold_meme', 'Ours Is Worse', 'a meme about the hold you live in', 'day', 'meme', 'the one its own people would post', 'Malacath, Talos, Boethiah', False, P)
challenge('god_meme', 'Careful Now', 'a meme about a god. Any god', 'day', 'meme', 'nerve, and whether it is funny enough to be forgiven', 'Sheogorath, Clavicus Vile, Mehrunes Dagon', True, P)
challenge('tired', 'Long Day', 'a selfie that shows what your day was like', 'day', 'selfie', 'how much of the day is in the face', 'Arkay, Mara, Zenithar', True)
challenge('serious', 'No Smiling', 'the most serious selfie you can manage', 'day', 'selfie', 'dignity, or how close they came to losing it', 'Jyggalag, Akatosh, Molag Bal', True)
challenge('where', 'Guess Where I Am', 'a selfie from somewhere worth being', 'day', 'selfie', 'the place, and whether one wants to be there', 'Kynareth, Nocturnal, Hircine')
challenge('weather', 'Skyrim, Again', 'a photo of the weather', 'day', 'photo', 'whether one feels it', 'Kynareth, Azura, Peryite', True)
challenge('small_photo', 'The Small Things', 'a photo of something small that nobody looks at', 'day', 'photo', 'the eye it took to see it', 'Namira, Dibella, Mara')
challenge('home_photo', 'Where I Live', 'a photo of a place you know well', 'day', 'photo', 'whether it looks lived in', 'Mara, Zenithar, Arkay')
challenge('six', 'In Six Words', 'your life in six words', 'day', 'words', 'how much is left out, and still there', 'Azura, Arkay, Vaermina', True)
challenge('job', 'Help Wanted', 'the strangest job on offer in Skyrim', 'day', 'words', 'whether one would apply', 'Clavicus Vile, Zenithar, Sheogorath')
challenge('rule', 'House Rules', 'the one rule your house has, and why', 'day', 'words', 'the story behind the rule', 'Sanguine, Jyggalag, Mara')
challenge('rumour', 'You Did Not Hear It from Me', 'a rumour about a place, not a person', 'day', 'words', 'whether it is all over Skyrim by evening', 'Mephala, Nocturnal, Vaermina', True)
challenge('weird_law', 'By Order of the Jarl', 'a law that must have a story behind it', 'day', 'words', 'the story one can guess', 'Jyggalag, Julianos, Peryite', True)
challenge('comeback', 'What I Should Have Said', 'the answer you only thought of on the way home', 'day', 'words', 'how much it would have hurt', 'Boethiah, Malacath, Mehrunes Dagon')
challenge('fear', 'Silly, Really', 'the silliest thing you are afraid of', 'day', 'words', 'that they mean it', 'Vaermina, Namira, Molag Bal')
challenge('luck', 'Lucky Me', 'the luckiest thing that ever happened to you', 'day', 'words', 'how nearly it went wrong', 'Nocturnal, Clavicus Vile, Akatosh', True)
challenge('smell', 'You Can Smell It', 'describe a smell so that everyone smells it', 'day', 'words', 'who has to open a window', 'Namira, Peryite, Dibella')
challenge('gift', 'You Should Not Have', 'the worst present you ever got', 'day', 'words', 'how they thanked for it', 'Mara, Sheogorath, Clavicus Vile')
challenge('trade_secret', 'Trade Secret', 'something about your trade that customers should not know', 'day', 'words', 'how many will never buy it again', 'Zenithar, Peryite, Nocturnal')
challenge('animal', 'That Goat Again', 'the worst animal you ever met', 'day', 'words', 'whose side one is on in the end', 'Hircine, Kynareth, Malacath', True)
challenge('tourist', 'Welcome to Skyrim', 'one thing every stranger gets wrong about Skyrim', 'day', 'words', 'how tired they are of explaining it', 'Talos, Kynareth, Akatosh', True)
challenge('honest_ad', 'Honest Work', 'an honest advertisement for your own services', 'day', 'words', 'whether the honesty sells it', 'Stendarr, Zenithar, Arkay')
challenge('last_meal', 'Last Meal', 'what you would eat before you are executed', 'day', 'words', 'whether one gets hungry or worried', 'Sanguine, Arkay, Molag Bal', True)
challenge('school', 'What They Taught Me', 'the best thing you learned the hard way', 'day', 'words', 'how hard the way was', 'Julianos, Boethiah, Hermaeus Mora', True)
challenge('ghosts', 'There Is Someone in the Cellar', 'what lives in your cellar', 'day', 'words', 'whether one still goes down there', 'Vaermina, Arkay, Meridia')
challenge('dream', 'Last Night', 'the strangest dream you had of late', 'day', 'words', 'that it could only be a dream, or that one is not sure', 'Vaermina, Azura, Sheogorath')
challenge('bet', 'I Bet You', 'a bet nobody could refuse', 'day', 'words', 'how fast one would take it, and how fast one would regret it', 'Clavicus Vile, Sanguine, Mehrunes Dagon', True)
challenge('one_word', 'One Word', 'Skyrim in one word, and no explanation', 'day', 'words', 'the word nobody else had, and everybody agrees with', 'Jyggalag, Akatosh, Kynareth', True)
challenge('neighbour', 'The People Next Door', 'the worst neighbour you ever had', 'day', 'words', 'whether the neighbour might be themselves', 'Malacath, Stendarr, Mara')
challenge('future', 'A Hundred Years On', 'what they will say about you in a hundred years', 'day', 'words', 'hope against honesty', 'Azura, Talos, Hermaeus Mora', True)

# ---- challenges of the week: 32 -------------------------------------------------------------------------------------
challenge('w_landmark', 'Pilgrimage of the Lens', 'visit this week\'s peaceful Skyrim landmark and capture the finest photo there', 'week', 'photo', 'composition, lighting, and capturing the spirit of the landmark', 'Kynareth, Dibella, Azura, Mara', True, landmark=True)
challenge('w_c_fitness', 'Temple of Iron', 'remove torso armor and post your finest training results shot (abs, legs, or glutes)', 'week', 'selfie', 'physique, discipline, lighting, and confidence', 'Dibella, Hircine, Malacath, Boethiah, Sanguine', False)
challenge('w_meme', 'Meme of the Week', 'one meme each, your very best', 'week', 'meme', 'the meme people will still quote next week', 'Sheogorath, Mephala, Clavicus Vile', True, P)
challenge('w_portrait', 'Portrait of the Week', 'one selfie each that says who you are', 'week', 'selfie', 'the face, the light, and that one knows them afterwards', 'Dibella, Azura, Vaermina')
challenge('w_photo', 'The World as It Is', 'one photo of Skyrim that somebody far away should see', 'week', 'photo', 'the picture that makes one homesick for a place one has never been', 'Kynareth, Akatosh, Azura', True)
challenge('w_dress', 'The Robe Makes the Mage', 'your finest clothes, in one picture', 'week', 'selfie', 'taste, effort, and the courage to be seen in it', 'Dibella, Clavicus Vile, Meridia')
challenge('w_short', 'Short of the Week', 'the best short put on SkyTube before the end', 'week', 'short', 'whether one watches it again', 'Meridia, Sheogorath, Dibella', True, 'wcShorts')
challenge('w_ballad', 'A Verse for the Hum', 'four lines on something that happened this week', 'week', 'words', 'whether a bard could sing it', 'Dibella, Talos, Azura', True)
challenge('w_speech', 'If I Were Jarl', 'your speech from the throne, in a few sentences', 'week', 'words', 'whether one would follow them, and how far', 'Boethiah, Talos, Molag Bal', True)
challenge('w_story', 'By the Hearth', 'a true story, told in three sentences', 'week', 'words', 'a beginning, a middle and an end one did not see coming', 'Arkay, Azura, Mara', True)
challenge('w_deal', 'The Worst Deal Ever Made', 'the worst bargain you, or someone you know, ever struck', 'week', 'words', 'how good it must have looked', 'Clavicus Vile, Zenithar, Mephala')
challenge('w_letter', 'Dear Stranger', 'a love letter to nobody in particular', 'week', 'words', 'whether a stranger would answer it', 'Mara, Dibella, Sanguine')
challenge('w_obituary', 'Not Dead Yet', 'an obituary for somebody who is alive and well', 'week', 'words', 'affection hidden in the spite, or the other way round', 'Arkay, Sheogorath, Namira', True)
challenge('w_inn', 'Come and Stay', 'an advertisement for the least inviting place in Skyrim', 'week', 'words', 'whether one starts to pack', 'Zenithar, Peryite, Kynareth')
challenge('w_plan', 'A Modest Proposal', 'one change that would make Skyrim better, or at least different', 'week', 'words', 'sense, or splendid nonsense', 'Julianos, Jyggalag, Sheogorath', True)
challenge('w_villain', 'You Have Come Far', 'your speech as the villain, just before you are beaten', 'week', 'words', 'grandeur, menace, and the moment it goes on too long', 'Molag Bal, Mehrunes Dagon, Boethiah', True)
challenge('w_letter_host', 'To Whom It May Concern', 'a letter of complaint to the one who set this', 'week', 'words', 'whether the complaint is deserved, which the host will judge', 'Sheogorath, Peryite, Jyggalag', True)

challenge('w_dark_meme', 'Buried for a Reason', 'the meme you never dared to post', 'week', 'meme', 'whether it should have stayed there', 'Namira, Boethiah, Vaermina', True, P)
challenge('w_character', 'Not Who You Think', 'one selfie that shows a side of you nobody knows', 'week', 'selfie', 'whether one looks at them differently afterwards', 'Mephala, Azura, Mara')
challenge('w_light', 'Good Light', 'one photo in which the light does the work', 'week', 'photo', 'the light, and that they waited for it', 'Meridia, Azura, Dibella', True)
challenge('w_lonely', 'Nobody for Miles', 'one photo of the loneliest place you know', 'week', 'photo', 'whether one wants to go there or run', 'Namira, Kynareth, Nocturnal', True)
challenge('w_caption', 'The Story of the Picture', 'three sentences on how it came to the picture above', 'week', 'caption', 'whether one believes it, and wishes it were true', 'Hermaeus Mora, Sheogorath, Mephala', True, P)
challenge('w_quest', 'Kindly Bring Me', 'a quest you would give a wandering hero', 'week', 'words', 'whether a hero would take it, and what it says about who gives it', 'Clavicus Vile, Hircine, Hermaeus Mora', True)
challenge('w_history', 'As It Truly Was', 'what really happened at some famous moment of history', 'week', 'words', 'how much more likely it is than the books', 'Akatosh, Julianos, Talos', True)
challenge('w_trial', 'In My Defence', 'your defence before the jarl, for something you certainly did', 'week', 'words', 'whether one would let them go', 'Stendarr, Nocturnal, Boethiah')
challenge('w_menu', 'The Feast', 'a menu for a feast in honour of your worst enemy', 'week', 'words', 'the malice in every course', 'Sanguine, Namira, Molag Bal')
challenge('w_guide', 'How to Survive', 'three rules for surviving your trade', 'week', 'words', 'that all three were learned from somebody who did not', 'Malacath, Zenithar, Arkay')
challenge('w_myth', 'Why the Mudcrab Walks Sideways', 'a myth that explains something small', 'week', 'words', 'whether one would tell it to children, and whether one should', 'Azura, Kynareth, Peryite', True)
challenge('w_reference', 'To Whoever Hires Them Next', 'a reference for the worst helper you ever had', 'week', 'words', 'politeness as a weapon', 'Peryite, Zenithar, Jyggalag')
challenge('w_vow', 'I Hereby Swear', 'a vow you will break by the end of the week', 'week', 'words', 'how solemn it is and how short it will last', 'Stendarr, Sanguine, Talos', True)
challenge('w_sermon', 'Sit Down, All of You', 'a sermon in praise of a god nobody prays to', 'week', 'words', 'whether one would leave a coin', 'Jyggalag, Namira, Malacath', True)
challenge('w_diary', 'Dear Diary', 'the page of your diary nobody was meant to read', 'week', 'words', 'what it does not say outright', 'Mephala, Mara, Vaermina')

RIDDLES = [
    ('I have a neck and no head, and I am passed around the table.', ['bottle', 'flask']),
    ('The more of me you take, the more you leave behind.', ['footsteps', 'steps', 'footprints']),
    ('I am always hungry and must be fed. The finger I touch will soon turn red.', ['fire', 'flame']),
    ('I have cities but no houses, woods but no trees, and water without fish.', ['map', 'a map']),
    ('I speak without a mouth and hear without ears. In the mountains I live.', ['echo']),
    ('What has teeth and cannot bite?', ['comb', 'saw', 'key']),
    ('I follow you all day and leave you at dusk.', ['shadow', 'your shadow']),
    ('What gets wetter the more it dries?', ['towel', 'cloth', 'rag']),
    ('I was carpenter, and house, and door for one who swims; now I wash up on the shore, empty.', ['shell', 'seashell', 'clam shell']),
    ('It belongs to you, and others use it more than you do.', ['name', 'my name', 'your name']),
    ('What can fill a hall and weighs nothing?', ['light', 'smoke', 'sound', 'song', 'music']),
    ('I have a bed and never sleep, a mouth and never eat.', ['river', 'stream']),
    ('Break me before you can use me.', ['egg']),
    ('He who makes it sells it. He who buys it does not use it. He who uses it does not know.', ['coffin', 'casket']),
    ('I am not alive, yet I grow; I have no lungs, yet I need air.', ['fire', 'flame']),
    ('What goes up and never comes down?', ['age', 'your age']),
    ('I have keys and open no door.', ['harpsichord', 'instrument', 'resonator', 'hurdy gurdy']),
    ('What runs all around the field and does not move?', ['fence', 'wall', 'hedge']),
    ('I shave every day, and my beard stays the same.', ['barber']),
    ('Say my name and I am gone.', ['silence', 'quiet']),
    ('Two brothers sit on either side of the road and never see each other.', ['eyes', 'eye', 'ears']),
    ('I have a hundred legs and cannot stand.', ['broom', 'brush']),
    ('The one who made me did not want me, the one who bought me did not need me, the one who needs me does not know it.', ['coffin', 'casket', 'grave']),
    ('I go through the door and never come in.', ['keyhole', 'lock', 'key']),
    ('Full by day and empty by night, and feet are all I eat.', ['shoes', 'boots', 'shoe', 'boot']),
    ('Feed me and I live. Give me a drink and I die.', ['fire', 'flame']),
    ('I am lighter than a feather, and the strongest cannot hold me for long.', ['breath', 'your breath']),
    ('I am yours the day you are given me, and once you have given me, you should keep me.', ['word', 'promise', 'your word']),
    ('White when I am born, I come from the sky, and I die in your hand.', ['snow', 'snowflake', 'snowflakes']),
]

for l in (Q, X, C):
    for x in l: x['gods'] = [g for g in x['gods'] if g != 'Mammon']
assert all(not x.get('only') for x in Q + X), 'zero player-only quests or events allowed!'
ids = [x['id'] for x in Q + X + C if x not in C] + ['c:' + c['id'] for c in C]
assert len(set(ids)) == len(ids), 'an id twice'
for c in C + X:
    need = {'selfie': 'wcSelfies', 'photo': 'wcSelfies'}.get(c.get('medium'))
    if need and need not in c['needs']: c['needs'].append(need)
text = json.dumps(dict(version=1, note='Quests, special events and challenges on Oculory. Written by tools/games/make_games.py; edit as you like: the plugin reads it when the game starts.',
                       quests=Q, events=X, challenges=C, riddles=[dict(q=q, a=a) for q, a in RIDDLES]), ensure_ascii=False, indent=1) + '\n'
if '--check' in sys.argv: sys.exit(0 if OUT.exists() and OUT.read_text(encoding='utf-8') == text else 'games.json is not what tools/games/make_games.py writes')
OUT.write_text(text, encoding='utf-8')
print(len(Q), 'quests (', sum(1 for q in Q if q['every']=='day'), 'day,', sum(1 for q in Q if q['every']=='week'), 'week),',
      len(X), 'events,', len(C), 'challenges (', sum(1 for c in C if c['every']=='day'), 'day,', sum(1 for c in C if c['every']=='week'), 'week),', len(RIDDLES), 'riddles')
