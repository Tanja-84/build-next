/* snd.h — звук: секвенсор на 68000, цифровой звук на Z80. */
#ifndef SND_H
#define SND_H
#include "types.h"
enum { SFX_NONE, SFX_CLICK, SFX_OK, SFX_DENY, SFX_BACK, SFX_TYPE, SFX_PAGE, SFX_SELECT, SFX_ORDER,
       SFX_SWORD, SFX_CLUB, SFX_BITE, SFX_BOW, SFX_GUN, SFX_CANNON, SFX_ZAP, SFX_SPIT, SFX_FIRE, SFX_MAGIC, SFX_MIND, SFX_HEAL, SFX_PREACH, SFX_ROAR,
       SFX_BOOM, SFX_BIGBOOM, SFX_SPLAT, SFX_SPLASH, SFX_CRUMBLE, SFX_DIE, SFX_DIE_ORC, SFX_DIE_BUG, SFX_DIE_BEAST,
       SFX_RANK, SFX_LEVEL, SFX_COIN, SFX_SLURP, SFX_BUILD, SFX_READY, SFX_PLACE, SFX_ALARM, SFX_PICK, SFX_HORN, SFX_MAGGOT, SFX_BEAT,
       SFX_SHEEP, SFX_COW, SFX_CHICKEN, SFX_WOLF, SFX_CROW, SFX_BUBBLE, SFX_WIN, SFX_LOSE,
       SFX_THUNDER, SFX_TOLL, SFX_STAMP, SFX_STEAM, SFX_BIRD, SFX_DICE, SFX_LAUGH,
       SFX_TALK0, SFX_TALK1, SFX_TALK2, SFX_TALK3, SFX_COUNT };      /* TALK: лепет персонажей — четыре тембра */
void snd_init(void);
void snd_tick(void);                 /* раз в VBlank */
enum { MUS_NONE, MUS_TITLE, MUS_BRIEF, MUS_WORLD, MUS_CAMP, MUS_CALM, MUS_CALM2, MUS_WAR, MUS_TRIBAL, MUS_ALIEN, MUS_LAMENT, MUS_BOSS, MUS_END, MUS_WIN, MUS_LOSE, MUS_QUEST, MUS_PARADE, MUS_COUNT };
#include "voices.h"                   /* enum VoiceId — из tools/gen_sound.py */
void mus_play(u16 id); void mus_restart(u16 id); extern u16 mus_now, mus_beat; int voice_busy(void);
extern volatile u16 mus_pos; extern volatile u8 mus_rush;      /* сколько кадров музыки сыграно; во сколько раз она спешит (парад на перемотке) */
void mus_duck(int on); void mus_stop(void); void mus_fade(void);
void sfx(u16 id); void sfx_tr(u16 id, s8 semis); void sfx_at(u16 id, s16 px, s16 py);      /* координаты карты в точках: за экраном тише или молча */
void voice(u16 id);
extern u8 opt_music, opt_sfx, opt_voice;
#endif
