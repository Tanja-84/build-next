-- weapons.lua — оружие игрока и его патроны (ADR-0008, docs/scripting.md).
--
-- bn.weapon{...} описывает оружие; номер слота — порядок описания (0, 1, 2 — клавиши 1, 2, 3).
-- Общее делает движок: прицел (угол и наклон взгляда; DEVLOG #066 — без автоприцела по высоте), расход
-- патрона, перезарядку `interval`, шум выстрела (будит врагов). Хук fire(p, ang, slope)
-- решает, что вылетает: p — вид игрока, ang — угол взгляда (BAM), slope — наклон прицела
-- (Z на 16384 единиц пути). Выстрел идёт из ствола: bn.shoot — луч, bn.projectile — снаряд
-- (скорость Q8 за тик).

local function per_tick(u) return u * 256 // 60 end   -- единиц в секунду → Q8 за тик

-- Направление взгляда: единичный вектор Q14 (как в движке: синус Q30 >> 16).
local function dir(ang) return bn.sar(bn.cos(ang), 16), bn.sar(bn.sin(ang), 16) end

-- DEVLOG #060: прицеливание (правая кнопка мыши). aim = { time — тиков к глазу, zoom — приближение, % (угол обзора
-- приложения), move — шаг в прицеле, % от обычного, scope — оптика: у глаза приложение рисует прицел вместо ствола }.
-- Кадры: anim.aim_in — к глазу (по доле пути), anim.aim — у глаза, anim.aim_fire — выстрел у глаза. Разброс выстрела
-- в fire сценария — от бедра к прицельному по bn.aiming(p) (0…100).
local function aimed(p, hip, aim) return hip - (hip - aim) * bn.aiming(p) // 100 end

-- кадры прицеливания ствола (тайлы rr_gtiles.py: к глазу 4, у глаза 4, выстрел у глаза — по fire_at)
local function with_aim(anim, P, fire_at, fire_len)
  anim.aim_in = { pic = P, n = 4, len = 10 }
  anim.aim = { pic = P + 4, n = 4, len = 240 }
  anim.aim_fire = { pic = P + 8, at = fire_at, len = fire_len }
  return anim
end

-- M15 (ADR-0023, DEVLOG #056): пистолет из пака автора ROOFRUN — магазин на 15 и патрон в патроннике,
-- перезарядка тактическая 1,72 с и пустого 2,12 с (по клипам пака), достать 0,5 с, осмотр 3 с (R при полном
-- магазине). Кадры в руках — пакет контента game/content/roofrun.tiles (рендер моделей пака в пиксель-арт,
-- game/content/src/roofrun/): 137 тайлов подряд с HUD_PISTOL. Без пакета — прежние VIEW_PISTOL*.
local P = bn.pic.HUD_PISTOL
local FIRE_AT = { 0, 1, 2, 3, 5, 7, 10, 15, 21, 30 }     -- кадры отдачи: 0; 0,017; 0,033 … 0,5 с клипа пака

local PISTOL = bn.weapon {
  name = "PISTOL", body = "pistol", interval = 12, max_ammo = 200, start = 48,   -- 5 выстрелов в секунду
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 4,
  mag = 15, chamber = true,
  reload = 103, reload_at = 48,                 -- магазин вставлен на 0,80 с
  reload_empty = 127, reload_empty_at = 35,     -- на 0,59 с; затвор — на 1,37 с
  equip = 30, inspect = 180,
  muzzle = { 200, 143 },                        -- M15.4: дуло в покое и при выстреле (кадр 426×240: 253, 172) — дымок
  aim = { time = 8, zoom = 115, move = 75 },    -- DEVLOG #060: у пака 0,11 с, ×1,15
  anim = with_aim({
    equip        = { pic = P + 0,   n = 10, len = 30 },
    idle         = { pic = P + 10,  n = 8,  len = 198 },
    idle_empty   = { pic = P + 18,  n = 8,  len = 198 },  -- затвор на задержке
    fire         = { pic = P + 26,  at = FIRE_AT, len = 36 },
    fire2        = { pic = P + 36,  at = FIRE_AT, len = 36 },
    fire3        = { pic = P + 46,  at = FIRE_AT, len = 36 },
    fire_last    = { pic = P + 56,  at = FIRE_AT, len = 36 },
    reload_empty = { pic = P + 66,  n = 26, len = 127 },
    reload       = { pic = P + 92,  n = 21, len = 103 },
    inspect      = { pic = P + 113, n = 24, len = 180 },
  }, bn.pic.HUD_AIM_PISTOL, FIRE_AT, 36),
  sounds = {
    reload       = { { 13, bn.snd.MAG_OUT }, { 48, bn.snd.MAG_IN } },
    reload_empty = { { 11, bn.snd.MAG_OUT }, { 27, bn.snd.MAG_DROP }, { 35, bn.snd.MAG_IN }, { 82, bn.snd.SLIDE } },
    equip        = { { 0, bn.snd.EQUIP }, { 15, bn.snd.SLIDE_RACK } },
    dry          = bn.snd.DRY,
  },
  fire = function(p, ang, slope)
    local sp, jt = aimed(p, 2, 0), aimed(p, 48, 8)                 -- разброс ±2 «шага» по 0,35°; у глаза — точно
    local a = bn.ang(ang + bn.rand(-sp, sp) * 0x400000)
    bn.sound(p, bn.snd.PISTOL)
    local jitter = bn.rand(-jt, jt)
    local damage = bn.rand(9, 14)
    bn.shoot(p, a, slope + jitter, damage)
  end,
}

local LAUNCHER = bn.weapon {
  name = "LAUNCHER", interval = 48, max_ammo = 30,
  view = bn.pic.VIEW_LAUNCHER, view_fire = bn.pic.VIEW_LAUNCHER_FIRE, fire_time = 5,
  fire = function(p, ang, slope)
    local speed = per_tick(1400)
    local cx, cy = dir(ang)
    bn.sound(p, bn.snd.LAUNCHER)
    bn.projectile(p, bn.proj.ROCKET, bn.div(cx * speed, 16384), bn.div(cy * speed, 16384), bn.div(slope * speed, 16384))
  end,
}

-- M15.8 (DEVLOG #058): руки с гранатой пака (rr_grenade.py): достать — клип Start (чека — на 0,3 с), бросок — Throw
-- (граната уходит из руки на 0,2 с: снаряд — на тике throw.at), после броска — следующая. Без пакета — VIEW_GRENADE.
local GRENADES = bn.weapon {
  name = "GRENADES", interval = 24, max_ammo = 20,
  view = bn.pic.VIEW_GRENADE, view_fire = bn.pic.VIEW_GRENADE_THROW, fire_time = 22, hide_empty = true,
  equip = 37, throw = { at = 12, len = 36 },
  anim = {
    equip = { pic = bn.pic.HUD_GRENADE + 0,  n = 10, len = 37 },
    idle  = { pic = bn.pic.HUD_GRENADE + 10, n = 6,  len = 60 },
    fire  = { pic = bn.pic.HUD_GRENADE + 16, n = 10, len = 36 },
  },
  sounds = { equip = { { 18, bn.snd.GRENADE_PIN } } },
  fire = function(p, ang, slope)
    local speed = per_tick(720)
    local cx, cy = dir(ang)
    bn.sound(p, bn.snd.THROW)
    -- бросок: плюс скорость игрока и чуть вверх
    bn.projectile(p, bn.proj.GRENADE, bn.div(cx * speed, 16384) + p.vx, bn.div(cy * speed, 16384) + p.vy,
                  bn.div(slope * speed, 16384) - per_tick(280 * 16))
  end,
}

-- M15.8 (DEVLOG #058): стволы пака ROOFRUN — слоты 3…8 (клавиши 4…9). Кадры в руках — пакет контента
-- (game/content/src/roofrun/rr_guns.py, rr_gtiles.py): по 96 номеров на ствол с BN_PIC_HUD_*, раскладка ниже —
-- как её печатает rr_gtiles.py. Тайминги — клипы пака (60 тиков = 1 с; «достать» — клип вдвое быстрее, как у
-- пистолета), скорострельность, магазин, разброс — WeaponDefinition пака; урон — в масштабе здешних врагов
-- (пистолет пака 30 → наш 9…14). Без пакета в руках — прежний VIEW_PISTOL.
local RIFLE_FIRE = { 0, 1, 2, 3, 5, 7, 10, 15 }            -- отдача: 0 … 0,25 с клипа Fire

-- выстрел пулей: угол ± spread «шагов» (0,35°), наклон ± jitter, урон lo…hi, звук snd; у глаза — aspread, ajitter
local function bullet(snd, spread, jitter, lo, hi, aspread, ajitter)
  return function(p, ang, slope)
    bn.sound(p, snd)
    local sp, jt = aimed(p, spread, aspread or 0), aimed(p, jitter, ajitter or 0)
    local a = bn.ang(ang + bn.rand(-sp, sp) * 0x400000)
    bn.shoot(p, a, slope + bn.rand(-jt, jt), bn.rand(lo, hi))
  end
end

-- стандартная раскладка ствола с магазином: достать, покой, выстрел, перезарядки, осмотр
local function gun_anim(P, L)
  return {
    equip        = { pic = P + L.equip[1],        n = L.equip[2],        len = L.equip[3] },
    idle         = { pic = P + L.idle[1],         n = L.idle[2],         len = L.idle[3] },
    fire         = { pic = P + L.fire[1],         at = RIFLE_FIRE,       len = 18 },
    reload       = { pic = P + L.reload[1],       n = L.reload[2],       len = L.reload[3] },
    reload_empty = { pic = P + L.reload_empty[1], n = L.reload_empty[2], len = L.reload_empty[3] },
    inspect      = { pic = P + L.inspect[1],      n = L.inspect[2],      len = L.inspect[3] },
  }
end

local SHOTGUN = bn.weapon {      -- BREACH-12: помповый, 9 дробин, заряжание по одному патрону, накачка после выстрела
  name = "BREACH-12", interval = 50, max_ammo = 56,
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 4,
  mag = 7,
  shells = { start = 43, insert = 54, insert_at = 16, finish = 48 }, pump = 45,
  equip = 60,
  muzzle = { 185, 125 },
  aim = { time = 10, zoom = 125, move = 65 },
  anim = with_aim({
    equip         = { pic = bn.pic.HUD_SHOTGUN + 0,  n = 10, len = 60 },
    idle          = { pic = bn.pic.HUD_SHOTGUN + 10, n = 6,  len = 356 },
    fire          = { pic = bn.pic.HUD_SHOTGUN + 16, len = 63,       -- отдача, затем накачка (Pump ×1,2)
                      at = { 0, 1, 2, 3, 5, 7, 10, 15, 18, 23, 28, 33, 38, 43, 48, 53, 58 } },
    reload_start  = { pic = bn.pic.HUD_SHOTGUN + 33, n = 6,  len = 43 },
    reload_insert = { pic = bn.pic.HUD_SHOTGUN + 39, n = 8,  len = 54 },
    reload_end    = { pic = bn.pic.HUD_SHOTGUN + 47, n = 7,  len = 48 },
    pump          = { pic = bn.pic.HUD_SHOTGUN + 54, n = 9,  len = 45 },
  }, bn.pic.HUD_AIM_SHOTGUN, { 0, 1, 2, 3, 5, 7, 10, 15, 18, 23, 28, 33, 38, 43, 48, 53, 58 }, 63),
  sounds = {
    equip         = { { 13, bn.snd.PUMP_BACK }, { 24, bn.snd.PUMP_FWD } },
    fire          = { { 23, bn.snd.PUMP_BACK }, { 28, bn.snd.SHELL }, { 35, bn.snd.PUMP_FWD } },
    reload_insert = { { 15, bn.snd.SHELL_IN } },
    pump          = { { 5, bn.snd.PUMP_BACK }, { 17, bn.snd.PUMP_FWD } },
    dry           = bn.snd.SG_DRY,
  },
  fire = function(p, ang, slope)
    bn.sound(p, bn.snd.GUN_SHOTGUN)
    local sp = aimed(p, 10, 7)
    for _ = 1, 9 do                                             -- дробь: разброс ±3,5° (у глаза ±2,5°)
      local a = bn.ang(ang + bn.rand(-sp, sp) * 0x400000)
      bn.shoot(p, a, slope + bn.rand(-150, 150), bn.rand(4, 7))
    end
  end,
}

local SMG = bn.weapon {          -- VX-9: электрический, 900 в минуту, батарея на 32
  name = "VX-9", interval = 4, max_ammo = 256,
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 3,
  mag = 32, chamber = true,
  reload = 163, reload_at = 133, reload_empty = 214, reload_empty_at = 168,
  equip = 54, inspect = 204,
  muzzle = { 186, 134 },
  aim = { time = 9, zoom = 135, move = 70 },
  anim = with_aim(gun_anim(bn.pic.HUD_SMG, { equip = { 0, 10, 54 }, idle = { 10, 6, 180 }, fire = { 16 },
                  reload = { 24, 16, 163 }, reload_empty = { 40, 21, 214 }, inspect = { 61, 17, 204 } }),
                  bn.pic.HUD_AIM_SMG, RIFLE_FIRE, 18),
  sounds = {
    reload       = { { 15, bn.snd.BATT_OUT }, { 93, bn.snd.BATT_IN } },
    reload_empty = { { 15, bn.snd.BATT_OUT }, { 94, bn.snd.BATT_IN }, { 157, bn.snd.SMG_CHARGE } },
    equip        = { { 4, bn.snd.REQUIP }, { 20, bn.snd.SMG_ARM } },
    dry          = bn.snd.DRY,
  },
  fire = bullet(bn.snd.GUN_SMG, 7, 120, 6, 10, 1, 16),
}

local AR = bn.weapon {           -- GRD-7: автомат, 600 в минуту, магазин 30 + патрон
  name = "GRD-7", interval = 6, max_ammo = 240,
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 3,
  mag = 30, chamber = true,
  reload = 178, reload_at = 146, reload_empty = 223, reload_empty_at = 175,
  equip = 56, inspect = 222,
  muzzle = { 178, 122 },
  aim = { time = 10, zoom = 160, move = 65 },
  anim = with_aim(gun_anim(bn.pic.HUD_AR, { equip = { 0, 10, 56 }, idle = { 10, 6, 204 }, fire = { 16 },
                  reload = { 24, 18, 178 }, reload_empty = { 42, 22, 223 }, inspect = { 64, 18, 222 } }),
                  bn.pic.HUD_AIM_AR, RIFLE_FIRE, 18),
  sounds = {
    reload       = { { 17, bn.snd.RMAG_OUT }, { 100, bn.snd.RMAG_IN } },
    reload_empty = { { 17, bn.snd.RMAG_OUT }, { 99, bn.snd.RMAG_IN }, { 163, bn.snd.RBOLT } },
    equip        = { { 10, bn.snd.RBOLT2 }, { 34, bn.snd.REQUIP } },
    dry          = bn.snd.DRY,
  },
  fire = bullet(bn.snd.GUN_AR, 6, 96, 10, 14, 0, 8),
}

local KR = bn.weapon {           -- КР-47: автомат, 600 в минуту, тяжелее и злее GRD-7
  name = "KR-47", interval = 6, max_ammo = 240,
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 3,
  mag = 30, chamber = true,
  reload = 172, reload_at = 140, reload_empty = 224, reload_empty_at = 176,
  equip = 54, inspect = 222,
  muzzle = { 176, 119 },
  aim = { time = 10, zoom = 145, move = 65 },
  anim = with_aim(gun_anim(bn.pic.HUD_KR, { equip = { 0, 10, 54 }, idle = { 10, 6, 200 }, fire = { 16 },
                  reload = { 24, 17, 172 }, reload_empty = { 41, 22, 224 }, inspect = { 63, 18, 222 } }),
                  bn.pic.HUD_AIM_KR, RIFLE_FIRE, 18),
  sounds = {
    reload       = { { 16, bn.snd.RMAG_OUT }, { 96, bn.snd.RMAG_IN } },
    reload_empty = { { 16, bn.snd.RMAG_OUT }, { 98, bn.snd.RMAG_IN }, { 164, bn.snd.RBOLT } },
    equip        = { { 10, bn.snd.RBOLT2 }, { 25, bn.snd.REQUIP } },
    dry          = bn.snd.DRY,
  },
  fire = bullet(bn.snd.GUN_KR, 6, 110, 12, 16, 1, 16),
}

local SNIPER = bn.weapon {       -- LONGSHOT: затворная, раз в секунду, 5 + патрон; оптика — правая кнопка мыши (×4)
  name = "LONGSHOT", interval = 60, max_ammo = 40,
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 4,
  mag = 5, chamber = true,
  reload = 188, reload_at = 155, reload_empty = 236, reload_empty_at = 186,
  equip = 60, inspect = 174,
  muzzle = { 171, 114 },
  aim = { time = 15, zoom = 400, move = 45, scope = true },
  anim = with_aim(gun_anim(bn.pic.HUD_SNIPER, { equip = { 0, 10, 60 }, idle = { 10, 6, 224 }, fire = { 16 },
                  reload = { 24, 19, 188 }, reload_empty = { 43, 24, 236 }, inspect = { 67, 14, 174 } }),
                  bn.pic.HUD_AIM_SNIPER, RIFLE_FIRE, 18),
  sounds = {
    reload       = { { 19, bn.snd.RMAG_OUT }, { 105, bn.snd.RMAG_IN } },
    reload_empty = { { 19, bn.snd.RMAG_OUT }, { 106, bn.snd.RMAG_IN }, { 174, bn.snd.RBOLT } },
    equip        = { { 18, bn.snd.RBOLT2 }, { 36, bn.snd.REQUIP } },
    fire         = { { 26, bn.snd.RBOLT }, { 40, bn.snd.RBOLT2 } },   -- затвор между выстрелами
    dry          = bn.snd.DRY,
  },
  fire = bullet(bn.snd.GUN_SNIPER, 8, 200, 48, 60, 0, 0),   -- с бедра — ±2,8°, в оптику — точно
}

local P19 = bn.weapon {          -- P-19: пистолет пака, 17 + патрон, затвор на задержке после последнего
  name = "P-19", body = "pistol", interval = 8, max_ammo = 170,
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 4,
  mag = 17, chamber = true,
  reload = 102, reload_at = 62, reload_empty = 126, reload_empty_at = 89,
  equip = 42, inspect = 180,
  muzzle = { 198, 144 },
  aim = { time = 10, zoom = 115, move = 75 },
  anim = with_aim({
    equip        = { pic = bn.pic.HUD_P19 + 0,  n = 8,  len = 42 },
    idle         = { pic = bn.pic.HUD_P19 + 8,  n = 6,  len = 188 },
    fire         = { pic = bn.pic.HUD_P19 + 14, at = FIRE_AT, len = 36 },
    idle_empty   = { pic = bn.pic.HUD_P19 + 24, n = 6,  len = 188 },
    fire_last    = { pic = bn.pic.HUD_P19 + 30, at = RIFLE_FIRE, len = 36 },
    reload       = { pic = bn.pic.HUD_P19 + 38, n = 17, len = 102 },
    reload_empty = { pic = bn.pic.HUD_P19 + 55, n = 21, len = 126 },
    inspect      = { pic = bn.pic.HUD_P19 + 76, n = 15, len = 180 },
  }, bn.pic.HUD_AIM_P19, RIFLE_FIRE, 18),
  sounds = {
    reload       = { { 12, bn.snd.MAG_OUT }, { 45, bn.snd.MAG_IN } },
    reload_empty = { { 11, bn.snd.MAG_OUT }, { 22, bn.snd.MAG_DROP }, { 34, bn.snd.MAG_IN }, { 81, bn.snd.SLIDE } },
    equip        = { { 0, bn.snd.EQUIP }, { 20, bn.snd.SLIDE_RACK } },
    dry          = bn.snd.DRY,
  },
  fire = bullet(bn.snd.GUN_P19, 4, 64, 9, 13, 0, 8),
}

-- DEVLOG #061: холодное оружие пака ROOFRUN (MeleeAbility, Player_Arena.prefab: oneHand — мачете, twoHand — пожарный
-- топор) — слоты 9 и 10, клавиша V (мачете → топор → ствол, что был в руках). Короткое нажатие огня — лёгкий удар (три
-- по кругу: справа, слева, сверху; нажал во время удара — следующий с его open), держать огонь дольше 0,22 с — замах,
-- держит замах, отпустил — тяжёлый удар; ПКМ — блок: удар зомби спереди — пятая часть урона, схватить не может.
-- Тайминги — пака (lightLen, lightHit, comboOpen, heavy*, block*; 60 тиков = 1 с), урон — в масштабе здешних врагов (как
-- пистолет пака 30 → наш 9…14: мачете 40/110 → 16/44, топор 65/170 → 26/68), дальность — 1,7 и 2 м (как пинок: 600
-- единиц — 1,7 м). Кадры — rr_melee.py, rr_gtiles.py --melee: по 64 номера с HUD_MACHETE и HUD_AXE.
local function melee_anim(P, L)
  return {
    equip      = { pic = P + 0,  n = 6,  len = L.equip },
    idle       = { pic = P + 6,  n = 6,  len = 120 },
    fire       = { pic = P + 12, n = 9,  len = L.light[1] },
    fire2      = { pic = P + 21, n = 9,  len = L.light[2] },
    fire3      = { pic = P + 30, n = 10, len = L.light[3] },
    heavy_wind = { pic = P + 40, n = 4,  len = L.wind },
    heavy_hold = { pic = P + 44, n = 2,  len = 30 },
    heavy      = { pic = P + 46, n = 8,  len = L.heavy },
    aim_in     = { pic = P + 54, n = 2,  len = 9 },          -- блок: к лицу, держит, принял удар
    aim        = { pic = P + 56, n = 2,  len = 60 },
    block_hit  = { pic = P + 58, n = 4,  len = 18 },
  }
end

local MACHETE = bn.weapon {
  name = "MACHETE", body = "pistol", interval = 6, max_ammo = 1,
  view = bn.pic.VIEW_PISTOL, equip = 21,
  aim = { time = 9, zoom = 100, move = 70 },
  melee = {
    light = {
      { len = 33, hit = { 10, 14 }, open = 15, range = 600, cone = 30, damage = 16, push = 600, targets = 2 },
      { len = 33, hit = { 10, 14 }, open = 15, range = 600, cone = 30, damage = 16, push = 600, targets = 2 },
      { len = 42, hit = { 16, 20 }, open = 20, range = 600, cone = 26, damage = 20, push = 900, targets = 1 },
    },
    heavy = { len = 36, hit = { 6, 10 }, range = 660, cone = 36, damage = 44, push = 2400, targets = 3 },
    hold = 13, wind = 18, block = 20,
    swing = bn.snd.BLADE_SWING, heavy_swing = bn.snd.BLADE_HEAVY, hit_sound = bn.snd.MACHETE_HIT, block_sound = bn.snd.BLOCK,
  },
  anim = melee_anim(bn.pic.HUD_MACHETE, { equip = 21, light = { 33, 33, 42 }, wind = 18, heavy = 36 }),
  sounds = { equip = { { 0, bn.snd.EQUIP } } },
}

local AXE = bn.weapon {
  name = "FIRE AXE", body = "rifle", interval = 8, max_ammo = 1,
  view = bn.pic.VIEW_PISTOL, equip = 24,
  aim = { time = 9, zoom = 100, move = 65 },
  melee = {
    light = {
      { len = 45, hit = { 15, 20 }, open = 22, range = 700, cone = 33, damage = 26, push = 900, targets = 2 },
      { len = 45, hit = { 15, 20 }, open = 22, range = 700, cone = 33, damage = 26, push = 900, targets = 2 },
      { len = 54, hit = { 22, 27 }, open = 28, range = 700, cone = 28, damage = 32, push = 1400, targets = 1 },
    },
    heavy = { len = 42, hit = { 8, 12 }, range = 770, cone = 40, damage = 68, push = 4000, targets = 3 },
    hold = 13, wind = 24, block = 20,
    swing = bn.snd.BLADE_SWING, heavy_swing = bn.snd.BLADE_HEAVY, hit_sound = bn.snd.AXE_HIT, block_sound = bn.snd.BLOCK,
  },
  anim = melee_anim(bn.pic.HUD_AXE, { equip = 24, light = { 45, 45, 54 }, wind = 24, heavy = 42 }),
  sounds = { equip = { { 0, bn.snd.EQUIP } } },
}

-- Патроны: не берутся, если запас полон; bn.set_ammo сам ограничивает запас max_ammo.
local function ammo(pic, slot, n, msg, gives_weapon)
  bn.item {
    pic = pic,
    pickup = function(p)
      if bn.ammo(p, slot) >= bn.max_ammo(slot) then return false end
      bn.set_ammo(p, slot, bn.ammo(p, slot) + n)
      if gives_weapon then p.weapons = p.weapons | (1 << slot) end
      return true, msg
    end,
  }
end

-- Само оружие: всегда берётся; новое — сразу в руки (достаёт, с короткой паузой перед выстрелом).
local function weapon(pic, slot, n, msg)
  bn.item {
    pic = pic,
    pickup = function(p)
      local fresh = (p.weapons & (1 << slot)) == 0
      bn.set_ammo(p, slot, bn.ammo(p, slot) + n)   -- до отметки «есть»: новое оружие приходит заряженным
      p.weapons = p.weapons | (1 << slot)
      if fresh then
        p.weapon = slot
        p.fire_timer = 20
      end
      return true, msg, bn.snd.PICKUP_WEAPON
    end,
  }
end

-- DEVLOG #061: холодное оружие — берётся один раз, в руки само не идёт (V)
local function blade(pic, slot, msg)
  bn.item {
    pic = pic,
    pickup = function(p)
      if (p.weapons & (1 << slot)) ~= 0 then return false end
      bn.set_ammo(p, slot, 1)
      p.weapons = p.weapons | (1 << slot)
      return true, msg, bn.snd.PICKUP_WEAPON
    end,
  }
end

ammo(bn.pic.AMMO_PISTOL, PISTOL, 20, bn.msg.AMMO_PISTOL)
ammo(bn.pic.AMMO_ROCKETS, LAUNCHER, 5, bn.msg.AMMO_ROCKETS)
ammo(bn.pic.AMMO_GRENADES, GRENADES, 3, bn.msg.AMMO_GRENADES, true)   -- гранаты — сами себе оружие
weapon(bn.pic.WEAPON_LAUNCHER, LAUNCHER, 6, bn.msg.LAUNCHER)
weapon(bn.pic.WEAPON_GRENADES, GRENADES, 5, bn.msg.GRENADES)
-- M15.8: стволы пака и патроны к ним (картинки на карте — пакет контента)
ammo(bn.pic.AMMO_SHELLS, SHOTGUN, 8, bn.msg.AMMO_SHELLS)
ammo(bn.pic.AMMO_SMG, SMG, 32, bn.msg.AMMO_SMG)
ammo(bn.pic.AMMO_AR, AR, 30, bn.msg.AMMO_AR)
ammo(bn.pic.AMMO_KR, KR, 30, bn.msg.AMMO_KR)
ammo(bn.pic.AMMO_SNIPER, SNIPER, 5, bn.msg.AMMO_SNIPER)
ammo(bn.pic.AMMO_P19, P19, 17, bn.msg.AMMO_P19)
weapon(bn.pic.ITEM_SHOTGUN, SHOTGUN, 8, bn.msg.SHOTGUN)
weapon(bn.pic.ITEM_SMG, SMG, 64, bn.msg.SMG)
weapon(bn.pic.ITEM_AR, AR, 60, bn.msg.AR)
weapon(bn.pic.ITEM_KR, KR, 60, bn.msg.KR)
weapon(bn.pic.ITEM_SNIPER, SNIPER, 10, bn.msg.SNIPER)
weapon(bn.pic.ITEM_P19, P19, 34, bn.msg.P19)
blade(bn.pic.ITEM_MACHETE, MACHETE, bn.msg.MACHETE)
blade(bn.pic.ITEM_AXE, AXE, bn.msg.AXE)

-- M15.3: ближний бой (пак ROOFRUN, KickAbility и GrabArms). Пинок — F: 0,62 с, удар на 0,19…0,38 с, 1,7 м;
-- толчок руками — огонь, когда патронов нет ни у одного оружия: 0,45 с. Цель отлетает от игрока (push, единиц в
-- секунду) и вздрагивает; урон — в масштабе здешних врагов (пехотинец — 30). Кадры ноги и рук — пакет контента.
bn.melee {
  kick = {
    len = 37, hit = { 11, 23 }, range = 600, cone = 35, damage = 12, push = 3000, cooldown = 8,
    swing = bn.snd.KICK, hit_sound = bn.snd.KICK_HIT,
    anim = { pic = bn.pic.HUD_KICK, n = 12, len = 37 },
  },
  shove = {
    len = 27, hit = { 5, 12 }, range = 420, cone = 40, damage = 5, push = 2000, cooldown = 6,
    swing = bn.snd.SHOVE, hit_sound = bn.snd.SHOVE_HIT,
    anim = { pic = bn.pic.HUD_SHOVE, n = 9, len = 27 },
  },
}

-- M15.7 (DEVLOG #059): тело игрока — герой пака (Tripo hero_commando, клипы ARDY h_*; rr_hero.py, rr_htiles.py). Его
-- видно в зеркалах, сквозь порталы и другим игрокам. Кадры ROT5 от HERO: семейства по стволу в руках (body оружия:
-- «rifle» — длинные, «pistol», «none» — граната, без оружия, в захвате) по 50 номеров — стоит 0, бег 5 (6 поз),
-- присел 35, огонь 40, в воздухе 45; пинок 150, гибель 155 (7 кадров).
bn.body {
  pic = bn.pic.HERO, family = 50, rep = 28,
  stand = 0, move = 5, move_frames = 6, crouch = 35, fire = 40, air = 45,
  kick = 150, die = 155, die_count = 7,
}
