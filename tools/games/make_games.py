#!/usr/bin/env python3
"""Quests, special events and challenges (2.5.0): writes dist/SKSE/Plugins/Oculory/games.json, which may be edited by hand.

quest: id, name, what ("{n}" is n), every (day or week), stat (what the ledger counts: src/Ledger.cpp), n, points, renown,
  gods (who likes to set it; anyone may), needs (settings that must be on), only ("you": only you can do it, everyone else
  gets a good day's, or week's, work at their trade in its place; "npc": not for you).
event: type: race (the first to reach n), most (the most by the end), contest (a picture contest the crowd decides), double,
  sale, guilds, hidden, riddle; hours it lasts.
challenge: what (the task as the host gives it), medium (words, meme, selfie, photo, short, caption), judge (what counts),
  dragons (a dragon may set it).
Run: python3 tools/games/make_games.py [--check]"""
import json, pathlib, sys

OUT = pathlib.Path(__file__).resolve().parents[2] / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'games.json'
Q, X, C = [], [], []

def quest(id, name, what, every, stat, n, points, gods='', needs='', only=''):
    Q.append(dict(id=id, name=name, what=what, every=every, stat=stat, n=n, points=points, renown=2 if every == 'day' else 10, gods=[g.strip() for g in gods.split(',') if g.strip()],
                  needs=needs.split(), only=only))
def event(id, name, what, type, hours, points, gods='', needs='', stat='', n=0, medium='', only=''):
    X.append(dict(id=id, name=name, what=what, type=type, hours=hours, points=points, renown=10, gods=[g.strip() for g in gods.split(',') if g.strip()], needs=needs.split(), stat=stat, n=n, medium=medium, only=only))
def challenge(id, name, what, every, medium, judge, gods='', dragons=False, needs=''):
    C.append(dict(id=id, name=name, what=what, every=every, medium=medium, judge=judge, points=300 if every == 'day' else 1000, renown=5 if every == 'day' else 12,
                  gods=[g.strip() for g in gods.split(',') if g.strip()], dragons=dragons, needs=needs.split()))

# ---- quests of the day: 35 ------------------------------------------------------------------------------------------
quest('likes', 'Well Liked', 'collect {n} likes', 'day', 'likes_got', 3, 150, 'Dibella, Mara, Clavicus Vile', 'wcReactions')
quest('kindness', 'Generous Soul', 'like {n} posts of other people', 'day', 'likes_given', 4, 100, 'Mara, Stendarr, Meridia', 'wcReactions')
quest('talk', 'Say Something', 'write {n} posts', 'day', 'posts', 3, 100, 'Talos, Julianos, Sheogorath')
quest('answers', 'Good Manners', 'answer {n} posts of other people', 'day', 'replies', 3, 120, 'Mara, Julianos, Azura')
quest('hyped', 'Burning Bright', 'have somebody hype a post of yours', 'day', 'hype_got', 1, 200, 'Mehrunes Dagon, Talos, Meridia', 'wcReactions wcFlare')
quest('hype', 'Fan the Flame', 'hype a post you really like', 'day', 'hype_given', 1, 100, 'Mehrunes Dagon, Sanguine, Meridia', 'wcReactions wcFlare')
quest('friend', 'A New Face', 'make a friend on SkyBook', 'day', 'friends', 1, 180, 'Mara, Sanguine, Mephala', 'sbFriends')
quest('ask', 'First Step', 'send somebody a friend request', 'day', 'requests', 1, 100, 'Mara, Kynareth, Mephala', 'sbFriends')
quest('selfie', 'Say Cheese', 'post a selfie', 'day', 'selfies', 1, 130, 'Dibella, Sheogorath, Vaermina', 'wcSelfies')
quest('photo', 'What the Eye Saw', 'post a photo of something other than yourself', 'day', 'photos', 1, 130, 'Kynareth, Hermaeus Mora, Azura', 'wcSelfies wcPhotos')
quest('gallery', 'Picture Perfect', 'get {n} likes on your pictures', 'day', 'pic_likes', 2, 180, 'Dibella, Meridia, Azura', 'wcReactions')
quest('meme', 'Court Jester', 'post a meme', 'day', 'memes', 1, 120, 'Sheogorath, Sanguine, Clavicus Vile', 'wcPictures')
quest('whispers', 'Between Us', 'whisper {n} times', 'day', 'whispers', 3, 100, 'Mephala, Nocturnal, Boethiah')
quest('faces', 'Without Words', 'answer {n} posts with nothing but emojis', 'day', 'emojis', 2, 100, 'Peryite, Sheogorath, Sanguine', 'wcEmoji')
quest('crabs', 'Claws Out', 'post {n} mudcrab emojis', 'day', 'crabs', 2, 100, 'Sheogorath, Hircine, Peryite', 'wcEmoji')
quest('wanted', 'Wanted', 'ask the market for something (WTB)', 'day', 'wanted', 1, 100, 'Zenithar, Clavicus Vile, Malacath')
quest('helpful', 'At Your Service', 'answer somebody who asks for goods or work', 'day', 'answers', 1, 150, 'Zenithar, Stendarr, Arkay', 'dlOn')
quest('deal', 'Shake On It', 'close a deal', 'day', 'deals', 1, 160, 'Zenithar, Clavicus Vile, Mephala', 'dlOn')
quest('sales', 'Open for Business', 'sell {n} things', 'day', 'sold', 8, 150, 'Zenithar, Clavicus Vile, Mammon', 'ecOn')
quest('earnings', 'Honest Coin', 'earn {n} gold', 'day', 'gold', 120, 150, 'Zenithar, Malacath, Arkay', 'ecOn')
quest('party', 'In Good Company', 'write {n} lines in party chat', 'day', 'party_lines', 4, 120, 'Sanguine, Talos, Hircine', 'ptParty')
quest('guild', 'Among Our Own', 'write {n} lines in your faction\'s chat', 'day', 'faction_lines', 3, 120, 'Malacath, Talos, Molag Bal', 'ptParty')
quest('shopping', 'Treat Yourself', 'buy something in the Flare shop', 'day', 'items', 1, 120, 'Dibella, Clavicus Vile, Sanguine', 'wcFlare')
quest('crowd', 'Draw a Crowd', 'write a post that gets five reactions', 'day', 'crowds', 1, 200, 'Talos, Sheogorath, Azura', 'wcReactions')
quest('short', 'Lights, Resonator', 'put a short on SkyTube', 'day', 'shorts', 1, 200, 'Dibella, Sheogorath, Meridia', 'wcShorts', 'npc')
quest('views', 'Seen', 'have your shorts watched {n} times', 'day', 'views', 40, 150, 'Hermaeus Mora, Meridia, Azura', 'wcShorts', 'npc')
quest('kitchen', 'Something Warm', 'cook {n} meals', 'day', 'cooked', 3, 110, 'Mara, Namira, Zenithar', '', 'you')
quest('books', 'Quiet Hour', 'read {n} books', 'day', 'books', 2, 110, 'Julianos, Hermaeus Mora, Azura', '', 'you')
quest('hunt', 'The Morning Hunt', 'bring down {n} animals', 'day', 'hunted', 3, 130, 'Hircine, Kynareth, Namira')
quest('forge', 'Strike While It Is Hot', 'make {n} weapons or pieces of armour', 'day', 'forged', 3, 140, 'Zenithar, Malacath, Mehrunes Dagon')
quest('brew', 'Something Is Bubbling', 'brew {n} potions', 'day', 'brewed', 4, 130, 'Peryite, Julianos, Namira')
quest('dungeon', 'Into the Dark', 'clear a dungeon', 'day', 'dungeons', 1, 200, 'Meridia, Boethiah, Malacath', '', 'you')
quest('places', 'Off the Road', 'discover {n} places', 'day', 'places', 2, 140, 'Kynareth, Azura, Hircine', '', 'you')
quest('undead', 'Rest, Please', 'put {n} undead back to rest', 'day', 'undead', 6, 160, 'Arkay, Meridia, Stendarr', '', 'you')
quest('locks', 'Nobody Saw', 'pick {n} locks', 'day', 'locks', 3, 120, 'Nocturnal, Mephala, Clavicus Vile', '', 'you')

# ---- quests of the week: 15 -----------------------------------------------------------------------------------------
quest('w_likes', 'Darling of the Hum', 'collect {n} likes', 'week', 'likes_got', 20, 800, 'Dibella, Clavicus Vile, Azura', 'wcReactions')
quest('w_hype', 'Bonfire', 'be hyped {n} times', 'week', 'hype_got', 4, 900, 'Mehrunes Dagon, Talos, Meridia', 'wcReactions wcFlare')
quest('w_posts', 'Never Silent', 'write {n} posts', 'week', 'posts', 15, 600, 'Talos, Sheogorath, Julianos')
quest('w_friends', 'Everybody\'s Friend', 'make {n} friends', 'week', 'friends', 3, 800, 'Mara, Sanguine, Mephala', 'sbFriends')
quest('w_sales', 'Market Leader', 'sell {n} things', 'week', 'sold', 45, 700, 'Zenithar, Clavicus Vile, Malacath', 'ecOn')
quest('w_gold', 'Heavy Purse', 'earn {n} gold', 'week', 'gold', 700, 700, 'Zenithar, Clavicus Vile, Arkay', 'ecOn')
quest('w_selfies', 'A Week of Faces', 'post {n} selfies', 'week', 'selfies', 5, 700, 'Dibella, Vaermina, Sheogorath', 'wcSelfies')
quest('w_crowds', 'Talk of Skyrim', 'write {n} posts that get five reactions', 'week', 'crowds', 3, 900, 'Talos, Azura, Boethiah', 'wcReactions')
quest('w_deals', 'Word Is Bond', 'close {n} deals', 'week', 'deals', 3, 800, 'Zenithar, Stendarr, Clavicus Vile', 'dlOn')
quest('w_shorts', 'The Director', 'put {n} shorts on SkyTube', 'week', 'shorts', 3, 900, 'Dibella, Sheogorath, Hermaeus Mora', 'wcShorts', 'npc')
quest('w_views', 'Must See', 'have your shorts watched {n} times', 'week', 'views', 400, 900, 'Meridia, Azura, Hermaeus Mora', 'wcShorts', 'npc')
quest('w_party', 'Follow Me', 'lead a full party', 'week', 'led', 1, 900, 'Talos, Malacath, Boethiah', 'ptParty')
quest('w_dungeons', 'Deeper Still', 'clear {n} dungeons', 'week', 'dungeons', 4, 1000, 'Meridia, Boethiah, Arkay', '', 'you')
quest('w_dragon', 'Wings Over Skyrim', 'take the soul of a dragon', 'week', 'dragons', 1, 1000, 'Akatosh, Hircine, Talos', '', 'you')
quest('w_quests', 'Somebody Has To', 'finish {n} of the matters in your journal', 'week', 'quests', 3, 900, 'Stendarr, Julianos, Azura', '', 'you')

# ---- special events: 10 ---------------------------------------------------------------------------------------------
event('e_selfie', 'The Mirror of Skyrim', 'the best selfie, and the crowd alone decides', 'contest', 36, 1200, 'Dibella, Clavicus Vile, Azura', 'wcReactions', medium='selfie')
event('e_meme', 'The Fool\'s Crown', 'the best meme, and the crowd alone decides', 'contest', 36, 1200, 'Sheogorath, Sanguine, Mephala', 'wcReactions wcPictures', medium='meme')
event('e_dragon', 'The Great Hunt', 'bring down a dragon', 'race', 72, 1500, 'Hircine, Akatosh, Mehrunes Dagon', '', 'dragons', 1, only='you')
event('e_double', 'The Day the Hum Paid Twice', 'every Flare point earned counts twice', 'double', 24, 0, 'Clavicus Vile, Zenithar, Sanguine', 'wcFlare')
event('e_guilds', 'The War of Banners', 'two factions, and whoever collects more likes', 'guilds', 48, 800, 'Boethiah, Talos, Malacath', 'wcReactions wcFlare')
event('e_sale', 'The Night Market', 'everything in the Flare shop for a third less', 'sale', 24, 0, 'Zenithar, Clavicus Vile, Nocturnal', 'wcFlare')
event('e_wager', 'A Prince\'s Wager', 'the first to collect {n} dislikes wins, for the Prince has wagered that nobody dares', 'race', 36, 1200, 'Boethiah, Molag Bal, Clavicus Vile, Sheogorath', 'wcReactions', 'dislikes_got', 4)
event('e_hidden', 'Hide and Seek', 'somebody has gone into hiding, and whoever stands before them first wins', 'hidden', 48, 1500, 'Nocturnal, Mephala, Hircine', '')
event('e_riddle', 'The Riddle of the Hum', 'the first right answer to a riddle wins', 'riddle', 24, 1000, 'Hermaeus Mora, Julianos, Azura', '')
event('e_crabs', 'The Mudcrab Moon', 'whoever posts the most mudcrabs by the end wins', 'most', 24, 1000, 'Sheogorath, Peryite, Hircine', 'wcEmoji', 'crabs', 0)

# ---- challenges of the day: 35 --------------------------------------------------------------------------------------
P = 'wcPictures'
challenge('meme', 'Meme of the Day', 'one meme each, on the theme', 'day', 'meme', 'the funniest picture and caption together', 'Sheogorath, Sanguine, Mephala', True, P)
challenge('dark_meme', 'Too Soon', 'the meme you should not have made', 'day', 'meme', 'the darkest joke that still makes one laugh', 'Namira, Vaermina, Boethiah', True, P)
challenge('work_meme', 'Another Day at Work', 'a meme about your trade or your master', 'day', 'meme', 'the truest one: anyone of that trade should wince', 'Zenithar, Malacath, Arkay', False, P)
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

# ---- challenges of the week: 15 -------------------------------------------------------------------------------------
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
    ('White when I am born, I come from the sky, and I die in your hand.', ['snow', 'snowflake', 'snowflakes']),
]

for l in (Q, X, C):
    for x in l: x['gods'] = [g for g in x['gods'] if g != 'Mammon']
ids = [x['id'] for x in Q + X + C if x not in C] + ['c:' + c['id'] for c in C]
assert len(set(ids)) == len(ids), 'an id twice'
assert [len([q for q in Q if q['every'] == e]) for e in ('day', 'week')] == [35, 15] and len(X) == 10 and [len([c for c in C if c['every'] == e]) for e in ('day', 'week')] == [35, 15], (len(Q), len(X), len(C))
for c in C + X:
    need = {'selfie': 'wcSelfies', 'photo': 'wcSelfies'}.get(c.get('medium'))
    if need and need not in c['needs']: c['needs'].append(need)
text = json.dumps(dict(version=1, note='Quests, special events and challenges on Oculory. Written by tools/games/make_games.py; edit as you like: the plugin reads it when the game starts.',
                       quests=Q, events=X, challenges=C, riddles=[dict(q=q, a=a) for q, a in RIDDLES]), ensure_ascii=False, indent=1) + '\n'
if '--check' in sys.argv: sys.exit(0 if OUT.exists() and OUT.read_text(encoding='utf-8') == text else 'games.json is not what tools/games/make_games.py writes')
OUT.write_text(text, encoding='utf-8')
print(len(Q), 'quests,', len(X), 'events,', len(C), 'challenges,', len(RIDDLES), 'riddles')
