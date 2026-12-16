-- weapons.lua — оружие игрока и его патроны (ADR-0008, docs/scripting.md).
--
-- bn.weapon{...} описывает оружие; номер слота — порядок описания (0, 1, 2 — клавиши 1, 2, 3).
-- Общее делает движок: прицел (угол и наклон взгляда, вертикальный автоприцел), расход
-- патрона, перезарядку `interval`, шум выстрела (будит врагов). Хук fire(p, ang, slope)
-- решает, что вылетает: p — вид игрока, ang — угол взгляда (BAM), slope — наклон прицела
-- (Z на 16384 единиц пути). Выстрел идёт из ствола: bn.shoot — луч, bn.projectile — снаряд
-- (скорость Q8 за тик).

local function per_tick(u) return u * 256 // 60 end   -- единиц в секунду → Q8 за тик

-- Направление взгляда: единичный вектор Q14 (как в движке: синус Q30 >> 16).
local function dir(ang) return bn.sar(bn.cos(ang), 16), bn.sar(bn.sin(ang), 16) end

-- M15 (ADR-0023, DEVLOG #056): пистолет из пака автора ROOFRUN — магазин на 15 и патрон в патроннике,
-- перезарядка тактическая 1,72 с и пустого 2,12 с (по клипам пака), достать 0,5 с, осмотр 3 с (R при полном
-- магазине). Кадры в руках — пакет контента game/content/roofrun.tiles (рендер моделей пака в пиксель-арт,
-- game/content/src/roofrun/): 137 тайлов подряд с HUD_PISTOL. Без пакета — прежние VIEW_PISTOL*.
local P = bn.pic.HUD_PISTOL
local FIRE_AT = { 0, 1, 2, 3, 5, 7, 10, 15, 21, 30 }     -- кадры отдачи: 0; 0,017; 0,033 … 0,5 с клипа пака

local PISTOL = bn.weapon {
  name = "PISTOL", interval = 12, max_ammo = 200, start = 48,   -- 5 выстрелов в секунду
  view = bn.pic.VIEW_PISTOL, view_fire = bn.pic.VIEW_PISTOL_FIRE, fire_time = 4,
  mag = 15, chamber = true,
  reload = 103, reload_at = 48,                 -- магазин вставлен на 0,80 с
  reload_empty = 127, reload_empty_at = 35,     -- на 0,59 с; затвор — на 1,37 с
  equip = 30, inspect = 180,
  muzzle = { 200, 143 },                        -- M15.4: дуло в покое и при выстреле (кадр 426×240: 253, 172) — дымок
  anim = {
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
  },
  sounds = {
    reload       = { { 13, bn.snd.MAG_OUT }, { 48, bn.snd.MAG_IN } },
    reload_empty = { { 11, bn.snd.MAG_OUT }, { 27, bn.snd.MAG_DROP }, { 35, bn.snd.MAG_IN }, { 82, bn.snd.SLIDE } },
    equip        = { { 0, bn.snd.EQUIP }, { 15, bn.snd.SLIDE_RACK } },
    dry          = bn.snd.DRY,
  },
  fire = function(p, ang, slope)
    local a = bn.ang(ang + bn.rand(-2, 2) * 0x400000)            -- разброс ±2 «шага» по 0,35°
    bn.sound(p, bn.snd.PISTOL)
    local jitter = bn.rand(-48, 48)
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

local GRENADES = bn.weapon {
  name = "GRENADES", interval = 42, max_ammo = 20,
  view = bn.pic.VIEW_GRENADE, view_fire = bn.pic.VIEW_GRENADE_THROW, fire_time = 22, hide_empty = true,
  fire = function(p, ang, slope)
    local speed = per_tick(720)
    local cx, cy = dir(ang)
    bn.sound(p, bn.snd.THROW)
    -- бросок: плюс скорость игрока и чуть вверх
    bn.projectile(p, bn.proj.GRENADE, bn.div(cx * speed, 16384) + p.vx, bn.div(cy * speed, 16384) + p.vy,
                  bn.div(slope * speed, 16384) - per_tick(280 * 16))
  end,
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

-- Само оружие: всегда берётся; новое — сразу в руки (с короткой паузой перед выстрелом).
local function weapon(pic, slot, n, msg)
  bn.item {
    pic = pic,
    pickup = function(p)
      local fresh = (p.weapons & (1 << slot)) == 0
      p.weapons = p.weapons | (1 << slot)
      bn.set_ammo(p, slot, bn.ammo(p, slot) + n)
      if fresh then
        p.weapon = slot
        p.fire_timer = 20
      end
      return true, msg, bn.snd.PICKUP_WEAPON
    end,
  }
end

ammo(bn.pic.AMMO_PISTOL, PISTOL, 20, bn.msg.AMMO_PISTOL)
ammo(bn.pic.AMMO_ROCKETS, LAUNCHER, 5, bn.msg.AMMO_ROCKETS)
ammo(bn.pic.AMMO_GRENADES, GRENADES, 3, bn.msg.AMMO_GRENADES, true)   -- гранаты — сами себе оружие
weapon(bn.pic.WEAPON_LAUNCHER, LAUNCHER, 6, bn.msg.LAUNCHER)
weapon(bn.pic.WEAPON_GRENADES, GRENADES, 5, bn.msg.GRENADES)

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
