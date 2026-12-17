"""rr_sounds.py — звуки пака автора ROOFRUN (ADR-0023, DEVLOG #056) → WAV и манифест roofrun.sounds.

Аргументы: корень распакованного пака (…/Assets/RoofrunArena/), каталог game/content.
Обработка — как у базового контента (make_sounds.py): ffmpeg → моно 22050 Гц 16 бит, тишина в начале прочь, не
длиннее max секунд с затуханием, пик −1 дБ; громкость в движке — volume манифеста. Пакет roofrun.bnsounds
(собирает CMake) грузится после base.bnsounds и заменяет звуки с этими номерами (ADR-0019: пакеты друг на друге).
Выстрелы и сухие короткие щелчки — без сжатия (как PCM_ALWAYS базы), остальное — IMA ADPCM, если не хуже 20 дБ.
"""
import os
import sys
import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import make_sounds as MS  # noqa: E402

PACK, CONTENT = sys.argv[1], sys.argv[2]
OWN, KIT = 'Demo/Audio/Own/', 'Kit/Audio/'
ZV = 'Demo/Audio/ZombieVoices/'

# звук (sim/bn_sounds.h) → файл пака, не длиннее (с), громкость 0..256, без сжатия
SOUNDS = [
    # пистолет: шесть вариантов выстрела (без глушителя — Own/Guns/Fire; игра выбирает случайный)
    ('PISTOL',  OWN + 'Guns/Fire/pistol_Fire_01.ogg', 0.9, 240, True),
    ('PISTOL2', OWN + 'Guns/Fire/pistol_Fire_02.ogg', 0.9, 240, True),
    ('PISTOL3', OWN + 'Guns/Fire/pistol_Fire_03.ogg', 0.9, 240, True),
    ('PISTOL4', OWN + 'Guns/Fire/pistol_Fire_04.ogg', 0.9, 240, True),
    ('PISTOL5', OWN + 'Guns/Fire/pistol_Fire_05.ogg', 0.9, 240, True),
    ('PISTOL6', OWN + 'Guns/Fire/pistol_Fire_06.ogg', 0.9, 240, True),
    # перезарядка (моменты — в game/scripts/weapons.lua, по AnimatedWeapon.sounds префаба пака)
    ('MAG_OUT',    OWN + 'Guns/Handling/pistol_mag_out_01.ogg', 0.5, 200, False),
    ('MAG_IN',     OWN + 'Guns/Handling/pistol_mag_in_01.ogg', 0.5, 210, False),
    ('MAG_DROP',   KIT + 'Weapons/mech_magdrop_0.ogg', 0.6, 150, False),
    ('SLIDE',      OWN + 'Guns/Handling/pistol_slide_01.ogg', 0.6, 210, False),
    ('SLIDE_RACK', OWN + 'Guns/Handling/pistol_slide_02.ogg', 0.6, 200, False),
    ('DRY',        KIT + 'Weapons/click_001.ogg', 0.3, 200, True),
    ('EQUIP',      KIT + 'Weapons/knife_draw_0.ogg', 0.5, 150, False),
    # гильзы о пол (их добавляет приложение после выстрела)
    ('SHELL',  KIT + 'Weapons/shell_fall_2.ogg', 0.7, 90, False),
    ('SHELL2', KIT + 'Weapons/shell_fall_3.ogg', 0.7, 90, False),
    ('SHELL3', KIT + 'Weapons/shell_fall_4.ogg', 0.7, 90, False),
    # пинок и толчок (KickAbility: swing — knife_swish, hit — impactSoft_heavy)
    ('KICK',      KIT + 'Weapons/knife_swish_0.ogg', 0.4, 190, False),
    ('KICK_HIT',  KIT + 'Impacts/impactSoft_heavy_000.ogg', 0.5, 240, False),
    ('SHOVE',     KIT + 'Weapons/knife_swish_2.ogg', 0.4, 170, False),
    ('SHOVE_HIT', KIT + 'Impacts/impactSoft_medium_000.ogg', 0.5, 220, False),
    # попадания пак (камень оставлен базовым: сухой скол, DEVLOG #054)
    ('IMPACT_FLESH',  KIT + 'Impacts/flesh_splat_000.ogg', 0.5, 170, False),
    ('IMPACT_FLESH2', KIT + 'Impacts/flesh_splat_001.ogg', 0.5, 170, False),
    ('IMPACT_FLESH3', KIT + 'Impacts/flesh_splat_002.ogg', 0.5, 170, False),
    ('IMPACT_METAL',  KIT + 'Impacts/impactMetal_medium_000.ogg', 0.5, 160, False),
    ('IMPACT_METAL2', KIT + 'Impacts/impactMetal_medium_001.ogg', 0.5, 160, False),
    ('IMPACT_METAL3', KIT + 'Impacts/impactMetal_medium_002.ogg', 0.5, 160, False),
    ('IMPACT_WOOD',   KIT + 'Impacts/impactWood_medium_000.ogg', 0.5, 160, False),
    ('IMPACT_WOOD2',  KIT + 'Impacts/impactWood_medium_001.ogg', 0.5, 160, False),
    ('IMPACT_GLASS',  KIT + 'Impacts/impactGlass_light_000.ogg', 0.5, 150, False),
    ('GLASS',         KIT + 'Impacts/glassBreak_000.ogg', 1.2, 200, False),
    # M15.8 (DEVLOG #058): стволы — по три (дробовик, снайперская, P-19 — по два) варианта выстрела, игра чередует;
    # в отличие от пистолета — ADPCM, если не хуже 20 дБ (у них 23…36 дБ): пакет 1,7 → ~1,1 МБ
    ('GUN_SMG',      OWN + 'Guns/Fire/smg_Fire_01.ogg', 0.7, 220, False),
    ('GUN_SMG2',     OWN + 'Guns/Fire/smg_Fire_03.ogg', 0.7, 220, False),
    ('GUN_SMG3',     OWN + 'Guns/Fire/smg_Fire_05.ogg', 0.7, 220, False),
    ('GUN_AR',       OWN + 'Guns/Fire/rifle_Fire_01.ogg', 0.9, 240, False),
    ('GUN_AR2',      OWN + 'Guns/Fire/rifle_Fire_03.ogg', 0.9, 240, False),
    ('GUN_AR3',      OWN + 'Guns/Fire/rifle_Fire_05.ogg', 0.9, 240, False),
    ('GUN_KR',       OWN + 'Guns/Fire/kr47_Fire_01.ogg', 0.9, 240, False),
    ('GUN_KR2',      OWN + 'Guns/Fire/kr47_Fire_03.ogg', 0.9, 240, False),
    ('GUN_KR3',      OWN + 'Guns/Fire/kr47_Fire_05.ogg', 0.9, 240, False),
    ('GUN_SNIPER',   OWN + 'Guns/Fire/sniper_Fire_01.ogg', 1.6, 256, False),
    ('GUN_SNIPER2',  OWN + 'Guns/Fire/sniper_Fire_03.ogg', 1.6, 256, False),
    # DEVLOG #065: дробовик — слоями (LAYER ниже): у выстрела пака 94 % энергии ниже 200 Гц, на колонках ноутбука он
    # звучал тише пистолета («мелкашка»); с хлёстким shotgun_shot из Kit и насыщением — на ~8 дБ громче пистолета
    ('GUN_SHOTGUN',  OWN + 'Guns/Fire/shotgun_Fire_01.ogg', 1.6, 256, True),
    ('GUN_SHOTGUN2', OWN + 'Guns/Fire/shotgun_Fire_03.ogg', 1.6, 256, True),
    ('GUN_P19',      KIT + 'Weapons/pistol_shot_0.ogg', 0.8, 230, False),
    ('GUN_P19_2',    KIT + 'Weapons/pistol_shot_1.ogg', 0.8, 230, False),
    # их перезарядка и затворы (моменты — в weapons.lua, по AnimatedWeapon.sounds префабов пака)
    ('RMAG_OUT',   OWN + 'Guns/Handling/rifle_mag_out_01.ogg', 0.5, 200, False),
    ('RMAG_IN',    OWN + 'Guns/Handling/rifle_mag_in_01.ogg', 0.5, 210, False),
    ('RBOLT',      OWN + 'Guns/Handling/rifle_bolt_01.ogg', 0.6, 210, False),
    ('RBOLT2',     OWN + 'Guns/Handling/rifle_bolt_02.ogg', 0.6, 200, False),
    ('REQUIP',     OWN + 'Guns/Handling/rifle_equip_01.ogg', 0.6, 170, False),
    ('BATT_OUT',   KIT + 'Weapons/smg_batt_out_0.ogg', 0.5, 200, False),
    ('BATT_IN',    KIT + 'Weapons/smg_batt_in_0.ogg', 0.5, 210, False),
    ('SMG_ARM',    KIT + 'Weapons/smg_arm_0.ogg', 0.6, 190, False),
    ('SMG_CHARGE', KIT + 'Weapons/smg_charge_0.ogg', 0.8, 190, False),
    ('PUMP_BACK',  OWN + 'Guns/Handling/shotgun_pump_back_01.ogg', 0.5, 220, False),
    ('PUMP_FWD',   OWN + 'Guns/Handling/shotgun_pump_fwd_01.ogg', 0.5, 220, False),
    ('SHELL_IN',   OWN + 'Guns/Handling/shotgun_shell_in_01.ogg', 0.5, 200, False),
    ('SG_DRY',     OWN + 'Guns/Handling/shotgun_dry_01.ogg', 0.4, 200, True),
    # граната и взрыв (Own/Grenade)
    ('THROW',     OWN + 'Grenade/grenade_throw_01.ogg', 0.6, 180, False),
    ('GRENADE_PIN', OWN + 'Grenade/grenade_pin_01.ogg', 0.6, 190, False),
    ('BOUNCE',    OWN + 'Grenade/grenade_bounce_01.ogg', 0.4, 170, False),
    ('EXPLOSION', OWN + 'Grenade/grenade_blast_01.ogg', 2.0, 256, False),
    # шаги автора (Kit/Audio/Player): камень, металл, дерево; приземление
    ('STEP',        KIT + 'Player/footstep_concrete_000.ogg', 0.4, 170, False),
    ('STEP2',       KIT + 'Player/footstep_concrete_001.ogg', 0.4, 170, False),
    ('STEP_METAL',  KIT + 'Player/footstep_metal_own_000.ogg', 0.4, 170, False),
    ('STEP_METAL2', KIT + 'Player/footstep_metal_own_001.ogg', 0.4, 170, False),
    ('STEP_WOOD',   KIT + 'Player/footstep_wood_000.ogg', 0.4, 170, False),
    ('STEP_WOOD2',  KIT + 'Player/footstep_wood_001.ogg', 0.4, 170, False),
    ('LAND',        KIT + 'Player/land_boots_0.ogg', 0.5, 190, False),
    # зомби (DEVLOG #060): у каждого вида свой голос — Office (ZOMBIE_*), бегун Paramedic, спринтер YoungWoman,
    # солдат Soldier, тяжёлый Brute; по два файла на роль
    ('ZOMBIE_IDLE',      ZV + 'Office/idle_01.ogg', 2.3, 170, False),
    ('ZOMBIE_IDLE2',     ZV + 'Office/idle_03.ogg', 2.3, 170, False),
    ('ZOMBIE_ALERT',     ZV + 'Office/chase_01.ogg', 1.9, 220, False),
    ('ZOMBIE_ALERT2',    ZV + 'Office/chase_02.ogg', 1.9, 220, False),
    ('ZOMBIE_ATTACK',    ZV + 'Office/attack_01.ogg', 1.0, 230, False),
    ('ZOMBIE_ATTACK2',   ZV + 'Office/attack_03.ogg', 1.0, 230, False),
    ('ZOMBIE_PAIN',      ZV + 'Office/hurt_01.ogg', 0.9, 220, False),
    ('ZOMBIE_PAIN2',     ZV + 'Office/hurt_02.ogg', 0.9, 220, False),
    ('ZOMBIE_DIE',       ZV + 'Office/death_01.ogg', 1.5, 230, False),
    ('ZOMBIE_DIE2',      ZV + 'Office/death_02.ogg', 1.5, 230, False),
    ('RUNNER_IDLE',      ZV + 'Paramedic/idle_01.ogg', 2.3, 170, False),
    ('RUNNER_IDLE2',     ZV + 'Paramedic/idle_03.ogg', 2.3, 170, False),
    ('RUNNER_ALERT',     ZV + 'Paramedic/chase_01.ogg', 1.9, 220, False),
    ('RUNNER_ALERT2',    ZV + 'Paramedic/chase_02.ogg', 1.9, 220, False),
    ('RUNNER_ATTACK',    ZV + 'Paramedic/attack_01.ogg', 1.0, 230, False),
    ('RUNNER_ATTACK2',   ZV + 'Paramedic/attack_03.ogg', 1.0, 230, False),
    ('RUNNER_PAIN',      ZV + 'Paramedic/hurt_01.ogg', 0.9, 220, False),
    ('RUNNER_PAIN2',     ZV + 'Paramedic/hurt_02.ogg', 0.9, 220, False),
    ('RUNNER_DIE',       ZV + 'Paramedic/death_01.ogg', 1.5, 230, False),
    ('RUNNER_DIE2',      ZV + 'Paramedic/death_02.ogg', 1.5, 230, False),
    ('SPRINTER_IDLE',    ZV + 'YoungWoman/idle_01.ogg', 2.3, 170, False),
    ('SPRINTER_IDLE2',   ZV + 'YoungWoman/idle_03.ogg', 2.3, 170, False),
    ('SPRINTER_ALERT',   ZV + 'YoungWoman/chase_01.ogg', 1.9, 220, False),
    ('SPRINTER_ALERT2',  ZV + 'YoungWoman/chase_02.ogg', 1.9, 220, False),
    ('SPRINTER_ATTACK',  ZV + 'YoungWoman/attack_01.ogg', 1.0, 230, False),
    ('SPRINTER_ATTACK2', ZV + 'YoungWoman/attack_03.ogg', 1.0, 230, False),
    ('SPRINTER_PAIN',    ZV + 'YoungWoman/hurt_01.ogg', 0.9, 220, False),
    ('SPRINTER_PAIN2',   ZV + 'YoungWoman/hurt_02.ogg', 0.9, 220, False),
    ('SPRINTER_DIE',     ZV + 'YoungWoman/death_01.ogg', 1.5, 230, False),
    ('SPRINTER_DIE2',    ZV + 'YoungWoman/death_02.ogg', 1.5, 230, False),
    ('SOLDIER_IDLE',     ZV + 'Soldier/idle_01.ogg', 2.3, 170, False),
    ('SOLDIER_IDLE2',    ZV + 'Soldier/idle_03.ogg', 2.3, 170, False),
    ('SOLDIER_ALERT',    ZV + 'Soldier/chase_01.ogg', 1.9, 220, False),
    ('SOLDIER_ALERT2',   ZV + 'Soldier/chase_02.ogg', 1.9, 220, False),
    ('SOLDIER_ATTACK',   ZV + 'Soldier/attack_01.ogg', 1.0, 230, False),
    ('SOLDIER_ATTACK2',  ZV + 'Soldier/attack_03.ogg', 1.0, 230, False),
    ('SOLDIER_PAIN',     ZV + 'Soldier/hurt_01.ogg', 0.9, 220, False),
    ('SOLDIER_PAIN2',    ZV + 'Soldier/hurt_02.ogg', 0.9, 220, False),
    ('SOLDIER_DIE',      ZV + 'Soldier/death_01.ogg', 1.5, 230, False),
    ('SOLDIER_DIE2',     ZV + 'Soldier/death_02.ogg', 1.5, 230, False),
    ('BRUTE_IDLE',       ZV + 'Brute/idle_01.ogg', 2.3, 170, False),
    ('BRUTE_IDLE2',      ZV + 'Brute/idle_03.ogg', 2.3, 170, False),
    ('BRUTE_ALERT',      ZV + 'Brute/chase_01.ogg', 1.9, 220, False),
    ('BRUTE_ALERT2',     ZV + 'Brute/chase_02.ogg', 1.9, 220, False),
    ('BRUTE_ATTACK',     ZV + 'Brute/attack_01.ogg', 1.0, 230, False),
    ('BRUTE_ATTACK2',    ZV + 'Brute/attack_03.ogg', 1.0, 230, False),
    ('BRUTE_PAIN',       ZV + 'Brute/hurt_01.ogg', 0.9, 220, False),
    ('BRUTE_PAIN2',      ZV + 'Brute/hurt_02.ogg', 0.9, 220, False),
    ('BRUTE_DIE',        ZV + 'Brute/death_01.ogg', 1.5, 230, False),
    ('BRUTE_DIE2',       ZV + 'Brute/death_02.ogg', 1.5, 230, False),
    # DEVLOG #061: мачете и топор — свист клинка (knife_swish пака: те же файлы, что у пинка, но с вариантами),
    # тяжёлый замах, удар по телу (Own/Gore: knife — мачете, axe — топор), блок — металл о металл
    ('BLADE_SWING',  KIT + 'Weapons/knife_swish_0.ogg', 0.5, 200, False),
    ('BLADE_SWING2', KIT + 'Weapons/knife_swish_1.ogg', 0.5, 200, False),
    ('BLADE_SWING3', KIT + 'Weapons/knife_swish_2.ogg', 0.5, 200, False),
    ('BLADE_SWING4', KIT + 'Weapons/knife_swish_3.ogg', 0.5, 200, False),
    ('BLADE_HEAVY',  KIT + 'Weapons/knife_swish_1.ogg', 0.6, 250, False),
    ('MACHETE_HIT',  OWN + 'Gore/knife_01.ogg', 0.8, 230, False),
    ('MACHETE_HIT2', OWN + 'Gore/knife_02.ogg', 0.8, 230, False),
    ('MACHETE_HIT3', OWN + 'Gore/knife_03.ogg', 0.8, 230, False),
    ('MACHETE_HIT4', OWN + 'Gore/knife_04.ogg', 0.8, 230, False),
    ('AXE_HIT',      OWN + 'Gore/axe_01.ogg', 0.9, 245, False),
    ('AXE_HIT2',     OWN + 'Gore/axe_02.ogg', 0.9, 245, False),
    ('AXE_HIT3',     OWN + 'Gore/axe_03.ogg', 0.9, 245, False),
    ('AXE_HIT4',     OWN + 'Gore/axe_04.ogg', 0.9, 245, False),
    ('BLOCK',        KIT + 'Impacts/impactMetal_heavy_000.ogg', 0.6, 220, False),
    ('BLOCK2',       KIT + 'Impacts/impactMetal_heavy_001.ogg', 0.6, 220, False),
    # DEVLOG #062: голос ползуна — OldWoman пака
    ('CRAWLER_IDLE',      ZV + 'OldWoman/idle_01.ogg', 2.3, 170, False),
    ('CRAWLER_IDLE2',     ZV + 'OldWoman/idle_03.ogg', 2.3, 170, False),
    ('CRAWLER_ALERT',     ZV + 'OldWoman/chase_01.ogg', 1.9, 220, False),
    ('CRAWLER_ALERT2',    ZV + 'OldWoman/chase_02.ogg', 1.9, 220, False),
    ('CRAWLER_ATTACK',    ZV + 'OldWoman/attack_01.ogg', 1.0, 230, False),
    ('CRAWLER_ATTACK2',   ZV + 'OldWoman/attack_02.ogg', 1.0, 230, False),
    ('CRAWLER_PAIN',      ZV + 'OldWoman/hurt_01.ogg', 0.9, 220, False),
    ('CRAWLER_PAIN2',     ZV + 'OldWoman/hurt_02.ogg', 0.9, 220, False),
    ('CRAWLER_DIE',       ZV + 'OldWoman/death_01.ogg', 1.5, 230, False),
    ('CRAWLER_DIE2',      ZV + 'OldWoman/death_02.ogg', 1.5, 230, False),
    ('ZOMBIE_BITE',    OWN + 'Gore/bite_01.ogg', 0.8, 220, False),
]


# DEVLOG #065: второй слой звука (файл пака, доля громкости) и насыщение tanh(k·x): «удар» и середина, которой у
# басовитого выстрела пака не хватало
LAYER = {'GUN_SHOTGUN': (KIT + 'Weapons/shotgun_shot_0.ogg', 0.8, 2.0),
         'GUN_SHOTGUN2': (KIT + 'Weapons/shotgun_shot_1.ogg', 0.8, 2.0)}


def layered(name, src, mx):
    a = MS.normalize(MS.shape(MS.decode(os.path.join(PACK, src)), mx))
    if name not in LAYER:
        return a
    f, gain, k = LAYER[name]
    b = MS.normalize(MS.shape(MS.decode(os.path.join(PACK, f)), mx))
    m = np.zeros(max(len(a), len(b)))
    m[:len(a)] += a
    m[:len(b)] += gain * b
    m /= np.abs(m).max()
    return MS.normalize(np.tanh(k * m) / np.tanh(k) * 32767.0)


def main():
    out = os.path.join(CONTENT, 'sounds', 'roofrun')
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith('.wav'):
            os.remove(os.path.join(out, f))
    lines = ['# roofrun.sounds — манифест soundpack: звуки пака автора ROOFRUN (ADR-0023, DEVLOG #056); делает',
             '# game/content/src/roofrun/rr_sounds.py. Пакет roofrun.bnsounds грузится после base.bnsounds и заменяет',
             '# звуки с этими номерами (выстрелы, магазин, гильзы, шаги, удары, зомби).']
    for name, src, mx, vol, pcm in SOUNDS:
        a = layered(name, src, mx)
        fn = name.lower() + '.wav'
        MS.write_wav(os.path.join(out, fn), a)
        snr = MS.adpcm_snr(a)
        keep = pcm or snr < MS.PCM_BELOW_DB
        lines.append(('sfx %-15s sounds/roofrun/%-20s volume=%d%s' % (name, fn, vol, ' pcm' if keep else '')).rstrip() +
                     '   # %s, ADPCM %.0f dB' % (os.path.basename(src), snr))
    with open(os.path.join(CONTENT, 'roofrun.sounds'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print('[sounds] %d' % len(SOUNDS))


if __name__ == '__main__':
    main()
