"""rr_sounds.py — звуки пака автора ROOFRUN (ADR-0023, DEVLOG #056) → WAV и манифест roofrun.sounds.

Аргументы: корень распакованного пака (…/Assets/RoofrunArena/), каталог game/content.
Обработка — как у базового контента (make_sounds.py): ffmpeg → моно 22050 Гц 16 бит, тишина в начале прочь, не
длиннее max секунд с затуханием, пик −1 дБ; громкость в движке — volume манифеста. Пакет roofrun.bnsounds
(собирает CMake) грузится после base.bnsounds и заменяет звуки с этими номерами (ADR-0019: пакеты друг на друге).
Выстрелы и сухие короткие щелчки — без сжатия (как PCM_ALWAYS базы), остальное — IMA ADPCM, если не хуже 20 дБ.
"""
import os
import sys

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
    ('GUN_SHOTGUN',  OWN + 'Guns/Fire/shotgun_Fire_01.ogg', 1.3, 256, False),
    ('GUN_SHOTGUN2', OWN + 'Guns/Fire/shotgun_Fire_03.ogg', 1.3, 256, False),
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
    # зомби: голоса двух видов на роль (Office и Soldier/Brute/Butcher), укус
    ('ZOMBIE_IDLE',    ZV + 'Office/idle_01.ogg', 2.2, 170, False),
    ('ZOMBIE_IDLE2',   ZV + 'Soldier/idle_02.ogg', 2.2, 170, False),
    ('ZOMBIE_ALERT',   ZV + 'Office/chase_01.ogg', 1.2, 220, False),
    ('ZOMBIE_ALERT2',  ZV + 'Brute/chase_02.ogg', 1.2, 220, False),
    ('ZOMBIE_ATTACK',  ZV + 'Office/attack_01.ogg', 1.0, 230, False),
    ('ZOMBIE_ATTACK2', ZV + 'Soldier/attack_03.ogg', 1.0, 230, False),
    ('ZOMBIE_PAIN',    ZV + 'Office/hurt_01.ogg', 0.9, 220, False),
    ('ZOMBIE_PAIN2',   ZV + 'Butcher/hurt_02.ogg', 0.9, 220, False),
    ('ZOMBIE_DIE',     ZV + 'Office/death_01.ogg', 1.5, 230, False),
    ('ZOMBIE_DIE2',    ZV + 'Soldier/death_02.ogg', 1.5, 230, False),
    ('ZOMBIE_BITE',    OWN + 'Gore/bite_01.ogg', 0.8, 220, False),
]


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
        a = MS.normalize(MS.shape(MS.decode(os.path.join(PACK, src)), mx))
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
