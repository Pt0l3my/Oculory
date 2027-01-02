#!/usr/bin/env python3
"""The Lexicon (2.3.0): writes dist/SKSE/Plugins/Oculory/lexicon.json, the guide to Oculory that the Dwemer began and the
gods keep. Each entry: id, title, chapter, keys (words that bring it up), needs (settings that must be on: an entry for
something switched off is not shown), text ([[id]], shown as the id itself, or [[id|words]] links to another entry), brief (what a person who
looks it up is told, for prompts), notes (in the margin, by whom).
Run: python3 tools/lexicon/make_lexicon.py [--check]"""
import json, pathlib, re, sys

OUT = pathlib.Path(__file__).resolve().parents[2] / 'dist' / 'SKSE' / 'Plugins' / 'Oculory' / 'lexicon.json'
E = []
def entry(id, title, chapter, keys, text, brief, notes=(), needs=()):
    E.append({'id': id, 'title': title, 'chapter': chapter, 'keys': keys, 'needs': list(needs), 'text': text.strip(), 'brief': brief, 'notes': [{'by': b, 'text': t} for b, t in notes]})

W, F, C, B, M, A = 'The Network', 'World and Trade', 'Conduct', 'SkyBook and SkyTube', 'Flare and standing', 'Work and coin'

entry('lexicon', 'This Lexicon', W, ['lexicon', 'guide', 'manual'], '''
This cube was cut in the tonal halls beneath the Reach, to set down how the [[network]] is to be used by those permitted to use it. The list of those permitted is on the last face. It is quite short.

The Architects wrote the first part. After the year 700 of the First Era the hand changes, and so does the number of hands: see [[keepers]].

Words in blue lead to their own entry. The search above reads every face of the cube at once.''',
  'The Lexicon is the network\'s own guide: begun by the Dwemer, continued by the gods, who also write in its margins. Anyone can look things up in it.',
  [('Hermaeus Mora', 'The last face is blank. I have read it anyway.'), ('Akatosh', 'They stopped in the middle of a sentence. We have not completed it. It was going to be rude.')])
entry('network', 'The resonance network', W, ['network', 'resonance', 'lattice', 'blackreach', 'how does this work'], '''
A tone, once struck, does not end. It becomes too quiet to be of use to anyone but us. The lattice under Skyrim gathers such tones, raises them, and gives them back wherever a [[resonator]] is tuned to it.

It needs no priest and no payment. It has not stopped once in the time this cube has existed, and it does not intend to. How it came to be is told under [[history|its making]].''',
  'The network runs on Dwemer machinery under Skyrim that never stopped; every resonator is tuned to it. The gods have kept it since the Dwemer vanished.', [('Sheogorath', 'I asked it to stop, once. It said no! I like it.')])
entry('history', 'How the lattice was made', W, ['history', 'dwemer', 'dwarves', 'dwarven', 'who made', 'who built', 'origin'], '''
Work began in what others call the Merethic Era, when the first halls were cut, and went on for some two thousand years. No Architect who laid a foundation expected to hear it speak. This was considered normal.

We do not pray. One does not pray to a tone; one tunes it. But a craftsman who refuses a good instrument is a fool, and the spirits our neighbours kneel to are, among other things, instruments of very great range. They were therefore consulted. Never all at once, and never twice on the same terms.

- For memory we applied to the one of the many eyes. He asked a secret for a secret and believes he came out ahead.
- For time between two notes, so that a word sent and a word heard may be the same word, to the Dragon.
- For the far edges, where a voice frays, to the Lady of Dusk and Dawn. She had been shown an empty box by one of ours some years before, and the talks were cool.
- For a will to answer at all, to the Trickster of bargains. The contract runs to eleven hundred plates. We wrote it.
- The Madgod was not consulted. He was found in the works, twice.

The lattice was complete in all but the last chord in the year 700 of what men call the First Era. The chord is to be struck this evening, after which''',
  'The Dwemer built the network over some two thousand years, from the Merethic Era to the year 700 of the First Era. They worshipped no one, but bargained with gods and Princes one by one for what the work needed. Then the whole people vanished within an hour, with the last sentence of their account unfinished.',
  [('Azura', 'The box was not empty. Ask them what became of them.'), ('Clavicus Vile', 'Plate nine hundred and six. Nobody ever reads plate nine hundred and six.'), ('Hermaeus Mora', 'Ahead, yes. I have all of it now, and they have none.')])
entry('keepers', 'The keepers', W, ['keeper', 'keepers', 'who runs', 'gods', 'divines', 'daedric prince', 'daedra', 'aedra'], '''
On the evening named under [[history|its making]] the Dwemer were gone, all of them, between one breath and the next. The lattice was not. It hummed to nobody for some years, slowly going flat.

Those who had lent it something came to see to their share: first one, then several, then, as word went round, nearly all. They have kept it in tune ever since, Divines and Princes alike, which is a longer peace than any of them has managed elsewhere. It has now lasted some thirty-seven centuries.

The keepers ask nothing for this. They mention it often.

They may be spoken to like anyone else in [[world|World]]. They may also answer.''',
  'Since the Dwemer vanished, some thirty-seven centuries ago, the Divines and the Daedric Princes keep the network in tune together, write in its guide and speak in World when they like. They say they want nothing for it.',
  [('Meridia', 'NOTHING AT ALL. My temple stands on Mount Kilkreath. Mind the step.'), ('Molag Bal', 'Ask in Markarth who kept them warm last winter.'), ('Arkay', 'It is a service. As is the other thing I do.'), ('Malacath', 'I was not asked to help build it. I was not asked to keep it. I am here. Remember who was.'), ('Talos', 'Late to the work, first at the watch. The door is open, whatever they nail over it.')])
entry('resonator', 'The resonator', W, ['resonator', 'slate', 'device', 'screen', 'phone'], '''
A plate of tuned brass with a face of glass, held in one hand and written on with the other. It shows the [[world|public channels]], [[whisper|whispers]] meant for its owner, and the pages of [[oculory|Oculory]]. Its two lenses take [[pictures]], one looking out, one looking at whoever holds it.

It is not to be used while walking down stairs.''',
  'A resonator is a Dwemer brass slate with a glass face; it shows the channels, whispers and Oculory\'s pages, and has a lens on each side.', [('Mara', 'Nor at table. Look at one another. And come to Riften when you have done so.')])
entry('oculory', 'Oculory', W, ['oculory', 'browser', 'site', 'skyrim.net'], '''
A window onto the pages the lattice keeps: Skyrim.net for the news, World chat, [[skybook|SkyBook]] for people, Guild Halls and [[businesses|Businesses]], [[jobs|Jobs & Services]] for contracts and custom craft orders, [[skytube|SkyTube]] for moving pictures, the [[flare-shop|Flare market]], the [[resolution-center|Resolution Center]] for disputes and rulings, and this [[lexicon|Lexicon]].''',
  'Oculory is the window onto the network\'s pages: Skyrim.net (news), World chat, SkyBook, Jobs & Services, SkyTube, the Flare market, the Resolution Center and the Lexicon.')
entry('news', 'The Network\'s news', W, ['news', 'herald', 'announcement'], '''
Where something of weight happens, the lattice hears it and says so, in every glass at once: deeds, deaths, shortages, honours. Nobody writes these lines. Anybody may talk about them.

What the news says of a person counts towards their [[flare]].''',
  'News lines come from the network itself; being in them adds to a person\'s renown.', [('Azura', 'It hears a little less than I do, and a little later.')], ['wcNews'])

entry('world', 'World', F, ['world chat', 'world channel', 'channel', 'general chat'], '''
The channel everyone reads. What is written here reaches every [[resonator]] in the province in the time it takes to regret it.

A message carries the kind it belongs to: Chat for general talk, [[defense|Defense]] for a threat to a place, and separate dedicated channels for [[trade|Trade]] (wares and services), [[lfm|LFM]] (real quests and doable jobs), and [[recruitment|Recruitment]] (factions and guilds seeking members). Keep each channel to its subject, or the [[moderators]] will remind you.''',
  'World is the channel everybody reads for general talk ([Chat]) and warnings ([Defense]). Dedicated channels exist for Trade (wares and services), LFM (real quests and doable jobs), and Recruitment (factions and guilds seeking members).')
entry('trade', 'Trade', F, ['trade channel', 'wts', 'wtb', 'where do i sell', 'selling'], '''
The channel for wares, work and prices. WTS offers a thing, WTB asks for one. Name the thing and the price; nobody has ever bought "something nice".

Under such a post the network sets a card: the thing, how many, the price. One buys, haggles or refuses on it, or sells, when it is a request. Several things have a small button each, and what is gone says so. Who sells may set out a dozen things in one post, each with its price.

Trade is for commerce only: gossip, stories of one's youth and idle chatter belong in [[world|World]]. Off-topic posts in Trade—and insulting 1-gold or predatory lowball scam bids on a seller's card—draw the [[moderators]] and can be reported right from the card.

An answer to a request may be settled in a [[whisper]]. What two people agree on there is a [[deal]].''',
  'Trade is strictly for wares, services and prices: WTS offers, WTB asks. Name the thing and the price: each gets a card under the post to buy or sell by. Idle chatter and insulting 1-gold scam bids in Trade are moderated and reportable.', [('Zenithar', 'Fair weight, fair price, and answer when you are written to. Offer one septim for steel and I will remember your name.'), ('Clavicus Vile', 'Or come to me. I always answer.')], ['wcTradeChannel'])
entry('lfm', 'LFM', F, ['lfm', 'lfg', 'looking for more', 'bounty', 'commission', 'doable', 'fake quest'], '''
The channel for real work that someone can actually carry out: unfinished quests from those who need hands in the hold, real non-quest Skyrim items to acquire and deliver on a card, [[pictures|photos]] and evidence taken on a [[resonator]], scouting shots of a place, [[skytube|SkyTube]] shorts, [[memes|meme commissions]], bounties on beasts and bandits, and [[skybook|SkyBook]] favours.

Every task posted in LFM must be genuine and completable. Idle gossip, wares for sale (see [[trade|Trade]]), faction recruiting (see [[recruitment|Recruitment]]), and invented errands for imaginary keys or nonexistent heirlooms are off-topic and draw the [[moderators]].''',
  'LFM is strictly for real, completable work: unfinished Skyrim quests, real non-quest item deliveries, photo/evidence/scouting commissions, SkyTube shorts, meme jobs, creature/bandit bounties, and SkyBook favours. Invented errands and idle chatter are off-topic.',
  [('Hircine', 'Name real prey. I have no patience for phantom deer.'), ('Peryite', 'A real task, completed in order, paid in full. Keep the chatter in World.')])
entry('recruitment', 'Recruitment', F, ['recruit', 'recruitment', 'recruiting', 'guild recruitment', 'join a faction', 'join a guild'], '''
The channel where Skyrim's public factions, guilds, colleges, legions and orders advertise for new members: what they stand for, who they are looking for, and where applicants should report in person.

Open orders—the Companions, the College of Winterhold, the Bards College, the Dawnguard, the Imperial Legion, the Stormcloaks—recruit openly here and keep full Guild Halls on [[skybook|SkyBook]] with rosters, ranks, applications, announcements, and a shared guild bank. Certain quieter orders in the Ratway or behind black doors do not advertise in public, and anyone claiming they do is lying or about to be visited.

Recruitment is strictly for faction and guild recruiting and inquiries about joining. General banter, wares and random quests belong in [[world|World]], [[trade|Trade]] or [[lfm|LFM]]; off-topic posts here draw the [[moderators]].''',
  'Recruitment ([Recruit] / /recruit) is where Skyrim\'s public factions and guilds advertise for new members and answer joining inquiries. Secret orders do not advertise openly. Off-topic chatter belongs in World, Trade or LFM.',
  [('Talos', 'Good steel and a clear call. Jorrvaskr and the Legion both know how to fill a hall.'), ('Nocturnal', 'Anyone advertising in my name has never met me.')])
entry('whisper', 'Whispers', F, ['whisper', 'private message', 'dm'], '''
A tone tuned to a single other plate. Nobody else hears it.

A whisper wants a reason: something the two of you share, an answer to what was asked in public, a matter that is no one else's, or arranging to meet in person. Ask someone in a whisper to step outside or meet you at an inn, hall or landmark at a given hour (or use /meet, or Meet up on their [[skybook|SkyBook]] page), and if they agree they will travel there and wait for you. A whisper to a stranger with wares nobody asked for is [[spam]].''',
  'A whisper reaches one person only. It needs a reason: something shared, an answer to what they asked in public, or arranging a meeting in person (/meet or in a whisper). Unasked offers to strangers are spam.', [('Nocturnal', 'Nobody else. Of course.')], ['wcNpcWhispersBetween'])
entry('replies', 'Replies', F, ['reply', 'replies', 'comment', 'quote'], '''
An answer hangs from the post it answers, with that post's first lines above it, so that nobody need shout a name across the province. A single emoji alone, or a picture, is an answer too, and is shown larger than words, as it usually says more.''',
  'A reply hangs from the post it answers; an emoji alone or a meme can be a reply.', (), ['wcReplies'])
entry('calls', 'Calls and marks', F, ['mention', 'ping', 'call somebody', 'bold', 'spoiler', 'edit', 'forward'], '''
A name with @ before it is a call. The plate of whoever is named chimes, and the [[replies|post]] stands out for them. The sign itself is not shown; the name is, in blue. Call those you want something from. A plate that chimes for nothing is soon left in a drawer.

Words may be marked: set heavy, slanted, underlined, struck out, or covered until a finger is laid on them. The cover is for secrets and the ends of stories. It is not a lock.

A post may be passed on, with the name of whoever wrote it. It may also be changed, which is noted on it, or taken back. What was read before that stays read.''',
  'An @ before a name calls that person: their resonator chimes. Words can be bold, slanted, struck out or hidden until touched. Posts can be passed on with the writer\'s name, changed (everyone sees that they were) or taken back.',
  [('Azura', 'Struck out is not unsaid.'), ('Hircine', 'I was called eleven times during one hunt. I found all eleven of them.')])
entry('emojis', 'Signs and mudcrabs', F, ['emoji', 'mudcrab', 'glyph', 'salt'], '''
Small faces for what the voice would have done. The lattice knows the common ones, some of Skyrim's own, and eighteen moods of the [[mudcrab]], which nobody here admits to having cut.

The salt shaker, tipped and pouring, says the writer is bitter. It is not a compliment and never was.

Dwemer glyphs wake only in plates whose [[flare]] is Resonant or brighter.

Anyone may cut a sign of their own: a picture, a name, a word on what it means. The lattice carries it to every plate, and by evening somebody has used it wrongly.''',
  'Emojis stand in for tone. People can make their own from a picture, with a name and a meaning, and everyone can use them. Skyrim has its own, eighteen mudcrab moods among them; the pouring salt shaker means someone is bitter; Dwemer glyphs need a Resonant flare.', [('Peryite', 'Eighteen is a good, orderly number.')], ['wcEmoji'])
entry('mudcrab', 'The mudcrab', F, ['mudcrab'], '''
See any shore. The [[emojis|signs]] show it happy, sad, enraged, smug, thinking, in love, dead, asleep, partying and in nine further conditions. Collectors exist. They speak of little else.''',
  'There are eighteen mudcrab emojis, one for each mood; some people collect them.', [('Sheogorath', 'NINETEEN. One is hiding.')], ['wcEmoji'])
entry('memes', 'Memes', F, ['meme', 'joke picture'], '''
A picture with few words on it, understood by everyone at once and explained by no one. The words are about something: a grudge, a neighbour, a price. A picture that is only dark, with words saying that it is dark, is not a meme. It is a dark picture.''',
  'A meme is a picture with a few words that everyone gets at once. It is about something or someone, not about the light in the picture.', [('Sanguine', 'My face is on eleven of them. Good.')], ['wcPictures'])
entry('defense', 'Calls for help', F, ['defense', 'attack', 'dragon attack'], '''
[Defense] is for a town, a farm or a road in danger. Say what, say where, say it once. The brave will come. The others will ask for pictures.''',
  '[Defense] is for a threat to a place: say what and where, once.', [('Talos', 'And then go yourself, if you can stand.')])

entry('rules', 'Rules of conduct', C, ['rule', 'rules', 'allowed', 'not allowed', 'banned', 'forbidden'], '''
The Architects had one rule: do not disturb the tone.

Those who keep the lattice now have found that insufficient. In short:

- Say what you like of kings, gods and each other's cooking. Quarrels, boasts and bad jokes are what the channel is for.
- Do not post the same thing again and again: see [[spam]].
- Do not come back and back to one person only to wound them: see [[cruelty]].
- Do not say where someone is who keeps it back: see [[whereabouts|doxxing]].
- Nude [[pictures]] of another person are allowed only with that person's consent. Sharing naked pictures of someone without consent is a grave offense: the subject may report it, moderators may ask the poster whether consent was given, and non-consensual images are removed.
- Someone's dead, someone's child and someone's grief are not material.
- Keep each channel to its subject: wares and services in [[trade|Trade]], real quests and doable tasks in [[lfm|LFM]], faction and guild recruiting in [[recruitment|Recruitment]], and everything else in [[world|World]]. Off-topic chatter in dedicated channels, insulting 1-gold trade scam bids, or inventing fake uncompletable jobs in LFM draw the [[moderators]]. A [[whisper]] wants a reason.

What becomes of those who disagree is set down under [[moderators]].''',
  'The network\'s rules: quarrels, boasts and jokes are fine in World [Chat], about anyone; no posting the same thing over and over, no hounding one person only to hurt them, no telling where someone is who keeps it back, nobody\'s dead, children or grief as material; keep Trade to commerce, LFM to real quests and doable tasks, and Recruitment to factions seeking members; a whisper needs a reason.',
  [('Stendarr', 'Mercy in the reading of these, and none in the breaking.'), ('Boethiah', 'I would strike the fourth. I have been outvoted.'), ('Molag Bal', 'As have I.')])
entry('moderators', 'The moderators', C, ['moderator', 'moderators', 'moderation', 'report', 'reported', 'warned', 'silenced', 'silence', 'moderating', "day's moderators", 'banned', 'off-topic', 'off topic'], '''
All of the [[keepers]]—every Divine and Daedric Prince—hold moderator rights whenever they are active in chat. Two of them each day, one Divine and one Prince, serve as today's hosts on duty, by a turn that nobody has managed to bribe. Their page tells who they are today, and so does [[oculory|Skyrim.net's front page]]. Whoever sets a contest or quest that day is also a [[hosts|host]].

Each morning both have a message of the day for everybody. The Princes' are read more often. The Divines have noticed.

They read. When someone is plainly at [[spam]], at [[cruelty]], at telling where another hides, sharing non-consensual nude [[pictures]] of another person, trade scams, faction impersonation, or posting off-topic chatter in [[trade|Trade]], [[lfm|LFM]] or [[recruitment|Recruitment]], a moderator speaks. For disputes, consent inquiries and reports involving specific people, a moderator pulls the involved parties—and only them—into a private session in the [[resolution-center|Resolution Center]] before closing the room with a brief public summary of the verdict and what was done.

Moderators command ten kinds of rulings: a formal warning, gold restitution fines paid to the injured party, [[flare|renown]] deductions, temporary restrictions from Trade, LFM, Recruitment, or picture posting, ordered public apologies in World chat, post redactions and image takedowns, binding truces that clear grudges, 24-hour moderator probation, a day-long [[curses|curse]], or three hours of silence for repeat offenders.

Anyone may report anyone from their [[skybook|SkyBook]] page or open a formal dispute in the [[resolution-center|Resolution Center]]. The god reads the evidence and hears both sides. A report made out of spite is read too, and remembered.

An apology in World is heard. It shortens a curse, or ends it. Nobody is ever sent away: the lattice was built to carry voices, not to choose them.''',
  'All the gods and Daedric Princes moderate World chat; each day two serve as Today\'s Hosts. Beyond warnings, curses and 3-hour silence, moderators issue gold fines, renown deductions, channel or media restrictions, ordered public apologies, post redactions, binding truces and probation. Disputes are heard privately in the Resolution Center (skyrim.net/cases). Nobody is banned.',
  [('Molag Bal', 'I asked for longer hours. I was told it is a turn.'), ('Stendarr', 'He was told by me.'), ('Clavicus Vile', 'For the record, the turn could be bribed. Nobody asked nicely.')], ['mdOn'])
entry('resolution-center', 'The Resolution Center', C, ['resolution center', 'tribunal', 'case', 'cases', 'dispute', 'appeal', 'witness', 'settlement', 'fine', 'probation', 'truce'], '''
The province's moderation tribunal on [[oculory|Skyrim.net]] (skyrim.net/cases). When a report, trade scam, non-consensual picture inquiry, harassment claim, or two-party dispute is opened, the presiding keeper summons only the accused, the aggrieved party, and any called witnesses into a private chamber.

While a session is open, nobody outside the chamber can read what is said inside—other cases appear on the docket only as sealed sessions. Participants may argue their side, summon witnesses to testify, offer an apology or gold settlement, or speak straight from the chatbox's temporary Case tab.

When the presiding Divine or Daedric Prince delivers a ruling, the room closes cleanly and a brief public verdict summary is posted to World chat and archived on the docket. Any party who believes a ruling unjust may file a formal appeal directly from the closed case record.''',
  'The Resolution Center (skyrim.net/cases) is Oculory\'s moderation tribunal: file reports or two-party disputes, join private case rooms, summon witnesses, offer apologies or settlements, review active sanctions, and appeal closed verdicts.',
  [('Julianos', 'Hear both sides before you pass sentence. Then write the sentence down.'), ('Zenithar', 'Restitution in coin teaches faster than ten lectures.'), ('Mephala', 'The sealed rooms are the most interesting ones. Pity I have to preside to read them.')], ['mdOn'])
entry('curses', 'Curses', C, ['curse', 'curses', 'cursed', 'cheese head', 'hex'], '''
What a keeper lays on somebody who was warned and went on. It lasts a day. Each of them has at least three, and is vain about them.

Some touch only the words: they come out backwards, as cheese, with a bill. Some touch the page on [[skybook|SkyBook]]. Some can be seen by all who pass: a halo that slips, a cloud with one customer, a hilt between the shoulders of someone who has not noticed. A few make a person fall over, dance, or be followed by a chicken. Whoever earns a second within the week may find the first one was the gentle form.

None of it harms, and none of it lasts. Children are left alone, and so is anyone who has something important to do that day. The book of all of them stands on the page of the [[moderators]].''',
  'A curse is laid by one of the day\'s moderators on whoever goes on after a warning. It lasts a day and does no harm: words that come out as cheese, a spoiled avatar, a halo that slips, a dagger hilt in the back, falling over, a chicken that follows. An apology in World shortens it or ends it.',
  [('Sheogorath', 'CHEESE! Sorry. The fourth one is mine. And the ninth. All the ones with cheese.'), ('Hircine', 'The chicken is not a joke. The chicken is a hunt.'), ('Boethiah', 'He still has not noticed.')], ['mdOn', 'mdCurses'])
entry('spam', 'Spam', C, ['spam', 'spamming', 'too many posts'], '''
The same tone struck without pause. It is any of these: one message sent again and again, also in slightly other words; wares pressed on people in [[whisper|whispers]] who asked for none; a name called until its owner answers; a row of signs without a word among them.

Writing much is not spam. Being tiresome is not spam either, though the two are often seen together.''',
  'Spam is the same message again and again (also reworded), wares whispered to people who did not ask, or calling a name until it answers. Writing a lot is not spam.', [('Hircine', 'A hunter calls once.')])
entry('cruelty', 'Cruelty', C, ['cruel', 'bully', 'bullying', 'harass', 'insult'], '''
An insult that lands is an art, and the channel has always kept a place for it. Its subject may answer in kind, and does.

It stops being one when it has no point but pain: when it follows one person from post to post, when it mocks what they were born as or whom they have buried. Then others may say so, and should.''',
  'A sharp insult is part of the talk. Following one person to hurt them, or mocking whom they buried or what they were born as, is not.', [('Mara', 'You may always simply not send it.'), ('Vaermina', 'I am asked to add: agreed. I have better hours for that.')])

entry('whereabouts', 'Whereabouts', C, ['doxxing', 'dox', 'doxx', 'whereabouts', 'location', 'where is', 'where are you', 'stalk'], '''
Every plate knows where it is. Whether anyone else does is for its holder to say: on their page on [[skybook|SkyBook]] a person shows their place to everyone, to their [[friends]], or to nobody. Innkeepers tend to the first. Certain guilds tend to the last, and the Architects told no one anything.

To tell the channel where someone is who keeps it back is called doxxing. It is no joke, no favour and no news. Those who keep the network take it up with whoever did it, and it costs them [[flare|renown]]. It has to be said of them: where you are yourself, and what you tag your own picture with, is your own affair.

That a smith is found at the smithy is not a secret, and saying so is not a crime.''',
  'People show where they are on SkyBook to everyone, to friends or to nobody. Telling the channel where someone is who keeps it back is doxxing: it costs renown, and the gods who keep the network step in.',
  [('Nocturnal', 'Ask me where anyone is. I will not say, and I will know that you asked.'), ('Hircine', 'A trail is found. It is not handed over.')], ['plOn'])

entry('skybook', 'SkyBook', B, ['skybook', 'profile', 'page', 'status', 'about me'], '''
A page for each person: their posts, their [[pictures]], whom they know, their [[friends]], what they [[work|do for a living]] and since when, [[whereabouts|where they are]] if they show it, and what they have [[achievements|earned]]. One's own page is one's own fault.

Two lines on it are written by whoever owns it: a status, for today, and a few words on who they are, for longer. Strangers read both before they decide whether to ask. What is left out is also read.''',
  'SkyBook gives everyone a page: posts, pictures, friends, their work and since when, their achievements, and two lines of their own: a status and a few words about themselves.', [('Dibella', 'Nobody has ever written "ordinary".')])
entry('friends', 'Friends', B, ['friend', 'friend request', 'unfriend'], '''
One asks, the other accepts or does not. The word is used loosely here, but not meaninglessly: friends hear of one another first, and answer one another sooner. The same friends count on [[skytube|SkyTube]].

A request declined is not a declaration of war. Several have been treated as one.

A friend may also write on one\'s page, where everyone reads it. That is rather the point.''',
  'A friend request on SkyBook may be accepted or declined; friends count on SkyBook and SkyTube alike, and may write on each other\'s pages. Who can\'t stand somebody blocks them, in front of everyone.', [('Mephala', 'Do watch who removes whom.')], ['sbFriends'])
entry('pictures', 'Selfies and photos', B, ['selfie', 'photo', 'picture', 'camera'], '''
The near lens takes the one who holds the plate. The far lens takes what they look at. Both take the light as it is, which explains much.

A person in a picture may dislike it. They may say so. They usually look like that.''',
  'A resonator\'s near lens takes selfies, the far one photos. People post them, and others comment.', [('Dibella', 'You are lovelier than you believe. Tilt it a little.')], ['wcSelfies'])
entry('skytube', 'SkyTube', B, ['skytube', 'short', 'video', 'views'], '''
Moving pictures, half a minute at most, made by whoever has a plate and an opinion. Each has its views, its likes and its maker's page. Tags in blue gather those of a kind.

A hundred views are pleasant. A thousand are remembered in a person's [[flare]].''',
  'SkyTube has short films people make on their resonators, with views, likes and tags; many views raise the maker\'s renown. The film button under your avatar makes one of what you see.', [('Meridia', 'A NEW HAND TOUCHES THE LENS. Point it at the light.')], ['wcShorts'])
entry('businesses', 'Businesses', B, ['business', 'enterprise', 'shop page', 'employer'], '''
Where people [[work]] together their house has a linkable page on [[skybook|SkyBook]] (`skyrim.net/skybook/business/...`) complete with its trade sign, description, staff, custom craft services, and open job contracts. Factions and Guild Halls carry linkable pages too (`skyrim.net/skybook/group/...`), and workers may share them directly in chat.''',
  'Shops, inns, forges, mills, mines, and factions all have linkable SkyBook pages showing their emblem, description, staff, services, and open vacancies.', (), ['ecOn'])
entry('jobs', 'Jobs & Services Exchange', B, ['jobs', 'contracts', 'vacancy', 'hire', 'self-employed', 'freelance', 'custom order', 'crafting order', 'courier'], '''
The province's employment board and craft commission exchange on [[oculory|Skyrim.net]] (`skyrim.net/jobs`). Factions, courts, inns, forges, and player enterprises post permanent, temporary, apprenticeship, and freelance contracts paying daily wages or completion bonuses.

In the Craft & Services directory, Skyrim's smiths, alchemists, court wizards, trainers, healers, and sellswords take real commissions—weapons, armor, potions, poisons, enchanted gear (in quantities up to 20), spell lessons, skill training, healing, and escorts—either collected in person or delivered straight to your inventory via Oculory Courier. You can also list yourself as Self-Employed and fulfill paid NPC commissions.''',
  'Oculory Jobs (skyrim.net/jobs) hosts permanent, temporary, and freelance contracts, self-employed listings, and real custom smithing, alchemy, enchanting, spell, training, healing, and escort orders with Collect or Oculory Courier delivery.',
  [('Zenithar', 'Honest craft, fair coin, and a signed ledger. This is work worth blessing.')])

entry('flare', 'Flare', M, ['flare', 'renown', 'tier', 'glow'], '''
How brightly a name burns in every glass, in ten degrees: Kindled, Burnished, Resonant, Harmonic, Crowned, Aetherium, Heartsung, Mythic, Ascendant and Et'Ada.

It rises with renown: when others [[reactions|like or hype]] what one posts, when the [[news]] tell of one's deeds, and a little by taking part. It cannot be bought. Offers have been made.

Mortals have reached Heartsung. The last two degrees are not for them.''',
  'Flare is how bright a name burns, in ten degrees from Kindled to Et\'Ada. It rises with renown: likes, hype, deeds in the news and, a little, taking part. It cannot be bought.', [('Akatosh', 'We did not set the last two aside. They were simply taken.')], ['wcFlare'])
entry('reactions', 'Reactions and hype', M, ['like', 'dislike', 'reaction', 'hype', 'boost', "thu'um"], '''
A post can be resonated with or struck with dissonance; both are counted beneath it, by whom, for all to see.

Hype is lent to each plate anew every day, more to the brighter, and spent on posts one favours: a Spark, an Ember, a Soul Gem and so on up to a Thu'um, which is heard. What is not spent is gone by morning.''',
  'Posts get likes and dislikes (any emoji counts as one or the other). Hype is lent to everyone each day to boost posts they favour, from a Spark to a Thu\'um; unspent hype is lost.', (), ['wcReactions'])
entry('achievements', 'Achievements', M, ['achievement', 'achievements', 'secret achievement', 'bronze', 'aetherium'], '''
The lattice counts. It cannot help it.

Everything one does here and much of what one does elsewhere is a rung on some ladder: posts, friends, swords forged, dragons slain. The rungs are Bronze, Silver, Gold and Aetherium. Each brings points for the [[flare-shop|market]], a little renown, and for good a small share more of either from then on.

There are also secrets. This entry is not permitted to say more, and has a list of who asked.''',
  'Achievements are ladders in Bronze, Silver, Gold and Aetherium for what people do on the network and off it (posts, friends, things sold or forged, deeds). Each gives Flare points and a small lasting bonus. Some are secret.', [('Hermaeus Mora', 'I know all of them. Ask me nicely. Bring a book.')], ['lgOn'])
entry('quests', 'Quests', M, ['quest', 'quests', 'quest of the day', 'quest of the week', 'special event', 'event', 'champion', 'what do the gods want'], '''
The Architects tested the lattice by asking it for things. The [[keepers]] ask the people on it.

Each morning one of them, a Divine or a Prince, wants something done before the night is over, and each week something that takes longer. So do dragons, those that are left. By evening there may be two or three such wishes. How many depends on who is in the mood; some keepers have not set anything since the lattice was new, and call it patience. Whoever wants it is its [[hosts|host]], and is the one to ask. It may be a dozen likes, a sword sold, a cave made quiet. Some want two things at once, or one thing from everybody together, or have a wager on with another keeper. Everyone who does it is paid in points and [[flare|renown]], and what one has done before it was set does not count. A card under the host's post says how far one is.

Where a thing cannot be asked of a miller, a good day at the mill will do.

Now and then, never twice in the same few days, there is something larger: points that count double, a [[flare-shop|market]] at half its senses, two [[orders]] set against each other, a riddle, somebody hiding. It is announced. It is always announced.

Whoever pleases one host more than anybody else becomes their champion, and wears it until somebody pleases them more.''',
  'Each day one or a few gods, Princes or living dragons set everyone a quest on the network, and each week one or a few bigger ones, as their mood has it, for Flare points and renown. Whoever set it hosts it: ask the host what is to be done, or read the card under their post. Every 3 to 10 days there is a special event. Whoever pleases one host the most is their champion. What is asked now stands on the page Quests and challenges (skyrim.net/quests).',
  [('Sheogorath', 'I asked for soup once. They brought SWORDS.'), ('Malacath', 'Finish it or do not begin.'), ('Paarthurnax', 'What is asked of you matters less than that you answer.')], ['qsOn', 'lgOn'])
entry('challenges', 'Challenges', M, ['challenge', 'challenges', 'contest', 'meme of the day', 'meme of the week', 'winner', 'verdict', 'entry', 'robbed'], '''
A quest has as many winners as it has hands. A challenge has one.

The [[hosts|host]] says what is wanted: a meme on a theme, a face that ought not to be shown, the worst line ever said to a tavern keeper. One answers the host's own post, once, or presses Enter on the card under it. A second answer takes the place of the first. Until the end the channel does what it always does, and gives [[reactions]].

Then the three best liked are laid before the host, who chooses. The host is not bound by the count, only to say why. This has caused feeling.

With fewer than three entries the time is stretched once. After that it is called off, and the host has something to say about that as well.

Winners hang in the [[hall|Hall of Echoes]].''',
  'A challenge is a contest of the day or the week held by a god, a Prince or a dragon, who never has two of them on at once: one entry each, as an answer to the host\'s post, before the time is up. The channel likes and dislikes; the host picks one of the three best liked, may overrule the crowd, and says why. Fewer than three entries: extended once, then cancelled.',
  [('Dibella', 'I look at all of them. Someone has to.'), ('Molag Bal', 'I have never been wrong. I have been outnumbered.'), ('Mara', 'You were lovely too, dear. All of you.')], ['chOn'])
entry('hosts', 'Hosts', M, ['host', 'hosts', 'chat host', "today's host", "today's hosts", 'who is hosting', 'hosting', 'on duty', 'game master'], '''
All of the [[keepers]] keep order. Only a few are hosts, and only while something of theirs is on.

A host is a Divine, a Prince or a dragon who has thought of something for everyone to do: a [[quests|quest]] for the day or the week, a [[challenges|challenge]], now and then something larger. It is their own idea, and they stand by it. They announce it themselves. They tell whoever asks what is to be done, how, until when and what it is worth. They remind, help, tease and complain. In the end they judge, where there is something to judge, and pay out in [[flare-shop|Flare points]] and [[flare|renown]].

There are as many hosts as there are things to do, often two or three on one day. One may ask any of them; each knows what the others have set, and has an opinion on it.

A host does not lay [[curses]] for it. That is for the [[moderators]], who may be somebody else entirely, or the same person in a worse mood.''',
  'Hosts are the gods, Daedric Princes and dragons who have set the channel something that is on now: the quest or challenge of the day or the week, or a special event. They made it up for the community, announce it, tell people what is asked and how, help and remind, judge, and pay out in Flare points and renown. Ask any of them what there is to do. (All gods and Princes are moderators; the day\'s two moderators are not the hosts.)',
  [('Mara', 'Ask me. I like being asked.'), ('Sanguine', 'I host. It is what I do. The quest is an excuse.'), ('Odahviing', 'You may ask. Speak up. I am rather high.')], ['qsOn'])
entry('hall', 'The Hall of Echoes', M, ['hall', 'hall of echoes', 'archive', 'past winners', 'old memes', 'code'], '''
What wins does not fade. It is struck again, once, into the wall of the last hall the Architects cut, and it stays.

Each has a mark, H and a number. Written anywhere in World, the mark leads there, and whoever reads it knows which one is meant. The Hall shows what won, what the host said of it, what came second and third and what was said of those, which is often the better reading.

One may still like it, dislike it, and say something. People do, for a day or three. After that it is quiet, until somebody brings an old one up again.''',
  'The Hall of Echoes on Oculory keeps every winner of a challenge with the host\'s verdict and the two runners-up. Each has a code like H27; written in World it is a link, and everyone knows which one is meant. People comment there too.',
  [('Hermaeus Mora', 'At last somebody else keeps things.'), ('Sheogorath', 'H1 was a cheese. H2 should have been.')], ['chOn'])
entry('flare-shop', 'The Flare market', M, ['flare points', 'flare shop', 'frame', 'badge', 'points'], '''
Points come with renown, with posts and with [[achievements]], and are spent on finery: frames, adornments, effects on one's name, a mudcrab for one's shoulder. Some wares are sold only to members of an order, some only around a holiday. A few are not sold at all: they come with the last rung of an [[achievements|achievement]], with a [[challenges|challenge]] won or with a god's favour, and no sum will move them.

None of it makes one brighter. It makes one more decorated, which is not the same, though it is often confused.''',
  'Flare points come with renown, posts and achievements and buy finery in the Flare market: frames, adornments, name effects. They do not raise flare itself.', [('Clavicus Vile', 'I designed the horns.')], ['wcFlare'])
entry('parties', 'Parties', M, ['party', 'group', 'lfm', 'lfg', 'invite'], '''
A handful of plates tuned to one another. What is said there stays there, as far as anyone can prove. Five is usual. The one who asked first leads.''',
  'A party is a small group with a channel of its own; one invites, the other joins or declines. LFM and LFG in World find people for one.')
entry('orders', 'Orders and badges', M, ['badge', 'faction', 'guild', 'order'], '''
The Companions, the College, the courts, the Legion and the rest tune their mark into their members' plates. It cannot be claimed, only given. Members have a channel of their own.

There is an order whose badge only its members can see. There is no such order.''',
  'Guilds, courts and orders give their members a badge beside the name and a faction channel; a badge is given, never claimed.', [('Nocturnal', 'Correct on both counts.')], ['wcBadges'])

entry('work', 'Work', A, ['job', 'work', 'living', 'employed', 'hiring'], '''
A page says what its owner does, where, and since when. The lattice reckons in years and is rarely corrected.

Smiths need ore, inns need meat, everyone needs firewood. When one runs short the others feel it, and [[trade|Trade]] is where they say so. See also [[markets]].''',
  'People\'s pages show their work, where and since when. Trades depend on each other: smiths need ore, inns need meat, and shortages show in Trade.', [('Zenithar', 'Work is love made visible. It is also, on the third day of a blocked mine, a great deal of swearing.')], ['ecOn'])
entry('markets', 'Markets and shortages', A, ['price', 'market', 'shortage', 'expensive', 'economy'], '''
What a town has much of is cheap there; what it lacks is dear. A flooded mine, a blight, wolves or a cart in a river will make a thing scarce for some days, and the [[news]] usually say why. Then more is brought, and the price goes back to where it was, and everyone says they knew it would.''',
  'Prices follow what a town has. Floods, blights, wolves and lost carts make things scarce for some days; the news say why, and prices come back.', (), ['ecOn'])
entry('offers', 'Offer cards', A, ['buy', 'haggle', 'offer', 'sold out', 'buy button'], '''
A thing for sale is shown as it is: the thing, how many remain, the price. Beneath stand three words. The first takes it. The second names another price, and the seller answers in the same place, so that a quarrel over four coins need not be read by the whole province. The third declines.

What is gone is marked as gone. It remains to be looked at, which some find painful.

An offer with a name on it was made with that person in mind. An offer in a [[whisper]] is no one else's concern. Whatever is agreed is a [[deal]].''',
  'Things for sale come with a card: the thing, how many are left, the price, and Buy, Haggle or Refuse. The seller answers a bid on the card itself. When all are gone it says sold out.', [('Clavicus Vile', 'I would have put the second word first.'), ('Zenithar', 'And I the first.')], ['dcOn'])
entry('deal', 'Deals', A, ['deal', 'agreement', 'bargain', 'haggle', 'refund'], '''
Two people agree in a [[whisper]], the gold changes hands, and the thing or the work follows in its own time. Most do as they said.

Where one does not, the lattice does not return the gold. It does remember, and so do people.''',
  'What two people agree on in a whisper is a deal: the gold is paid and the goods or the work follow. Most are kept; when one goes wrong there is no refund, only a reputation.', [('Mephala', 'Some of the most interesting deals never mention gold.'), ('Boethiah', 'Or witnesses.')], ['dlOn'])

ids = [e['id'] for e in E]
bad = [i for i in ids if ids.count(i) > 1]
for e in E:
    for m in re.findall(r'\[\[([^\]|]+)', e['text']):
        if m not in ids: bad.append(e['id'] + ' -> ' + m)
if bad: sys.exit('wrong: ' + ', '.join(bad))
chapters = [W, F, C, B, M, A]
text = json.dumps({'version': 1, 'chapters': chapters, 'entries': E}, ensure_ascii=False, indent=1) + '\n'
if '--check' in sys.argv:
    sys.exit(0 if OUT.exists() and OUT.read_text(encoding='utf-8') == text else 'lexicon.json is not what tools/lexicon/make_lexicon.py writes')
OUT.write_text(text, encoding='utf-8')
print(len(E), 'entries,', len(text), 'bytes')
