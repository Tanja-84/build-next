-- enemies.lua — враги «вертикального среза»: пехотинец и дрон (ADR-0008, docs/scripting.md).
--
-- Сценарий решает, движок выполняет. Хук получает таблицу-вид актёра `a`: поля state, timer,
-- cooldown, unseen, wander, wander_ang, gx, gy, flags, target, health, pic, ang можно менять
-- (движок заберёт их после вызова); x, y, z, sector, id — только читать (их меняют службы
-- движка: bn.move, bn.fall, bn.hover). Своего состояния у сценария нет: всё, что нужно помнить,
-- — в полях актёра.
--
-- Только целые числа: деление — `//` (вниз) или bn.div (к нулю, как в C), сдвиг вправо со
-- знаком — bn.sar, углы — 32-битные BAM (bn.ang обрезает до 32 бит).

local S = bn.state                 -- SLEEP, CHASE, ATTACK, PAIN, DYING
local SEEN = 2                     -- бит a.flags: цель видна (бит 1 — «на земле» — ставит движок)
local SLEEP_AFTER = 900            -- тиков без цели → снова спать (15 с)
local ATTACK_RANGE = 7000

local function per_tick(u) return u * 256 // 60 end   -- единиц в секунду → Q8 за тик

-- Выстрел: пехотинец — луч с разбросом (дальше — промахи чаще), дрон — сгусток плазмы.
local function attack(a, p, def)
  local px, py, pz, peye, pheight = bn.player(p)
  local ex, ey, ez = a.x, a.y, bn.eye(a)
  local dx, dy = px - ex, py - ey
  local dist = bn.isqrt(dx * dx + dy * dy) + 1
  if def.weapon == "hitscan" then
    local tz = pz - pheight * 5 // 8
    local spread = 3 + dist // 1024
    local ang = bn.ang(bn.atan2(dy, dx) + bn.rand(-spread, spread) * 0x800000)
    local vz = bn.i32(bn.muldiv(tz - ez, 16384, dist)) + bn.rand(-spread, spread) * 64
    bn.sound(a, def.sounds.shot)
    bn.shoot(a, ang, vz, bn.rand(def.damage[1], def.damage[2]))
  else
    local speed = per_tick(def.shot_speed)
    local vx, vy = bn.muldiv(dx, speed, dist), bn.muldiv(dy, speed, dist)
    local vz = bn.muldiv(peye - ez, speed, dist)
    bn.sound(a, def.sounds.shot)
    bn.projectile(a, def.projectile, vx, vy, vz)
  end
end

-- «Мозг» бодрствующего врага: видеть, преследовать, атаковать, обходить, засыпать.
local function think(a, def)
  if a.cooldown > 0 then a.cooldown = a.cooldown - 1 end
  if a.state == S.PAIN then
    a.pic = def.frames.pain
    a.timer = a.timer - 1
    if a.timer <= 0 then a.state = S.CHASE end
    return
  end
  local p = bn.target(a)
  if p < 0 then return end
  a.target = p
  local tx, ty = bn.player(p)
  local mx, my = a.x, a.y
  -- видимость — раз в 4 тика (у каждого врага свой сдвиг)
  if ((bn.tick() + a.id) & 3) == 0 then
    if bn.sees(a, p) then
      a.unseen = 0
      a.gx, a.gy = tx, ty
      a.flags = a.flags | SEEN
    else
      a.flags = a.flags & ~SEEN
    end
  end
  local seen = (a.flags & SEEN) ~= 0
  if not seen then
    a.unseen = a.unseen + 1
    if a.unseen > SLEEP_AFTER then
      a.state = S.SLEEP                -- движок переносит спящего в список «спящих»
      a.pic = def.frames.idle
      return
    end
  end
  local dx, dy
  if seen then dx, dy = tx - mx, ty - my else dx, dy = a.gx - mx, a.gy - my end
  local dist = bn.isqrt(dx * dx + dy * dy)

  if a.state == S.ATTACK then
    a.ang = bn.atan2(ty - my, tx - mx)
    a.pic = def.frames.fire
    a.timer = a.timer - 1
    if a.timer == 8 and seen then attack(a, p, def) end
    if a.timer <= 0 then
      a.state = S.CHASE
      a.cooldown = bn.rand(def.cooldown[1], def.cooldown[2])
    end
    return
  end
  if seen and a.cooldown == 0 and dist < ATTACK_RANGE and bn.rand(0, 24) == 0 then
    a.state = S.ATTACK
    a.timer = 16
    return
  end

  -- движение: к цели; вплотную — стоп (дрон держит дистанцию); упёрся — обход в сторону
  local want = false
  local mang = bn.atan2(dy, dx)
  if a.wander > 0 then
    a.wander = a.wander - 1
    mang = bn.ang(a.wander_ang)
    want = true
  elseif def.flies then
    if dist > 1400 or (not seen and dist > 64) then want = true
    elseif seen and dist < 800 then mang = bn.ang(mang + 0x80000000); want = true end
  elseif dist > (seen and 600 or 64) then
    want = true
  end
  if want then
    local hit = bn.move(a, mang, def.speed)
    if hit and a.wander == 0 then
      a.wander = bn.rand(20, 45)
      local side = (bn.rand(0, 1) ~= 0) and 0x40000000 or 0xC0000000
      local jitter = bn.rand(-16, 16) * 0x1000000
      a.wander_ang = bn.i32(mang + side + jitter)
    end
    if not seen and dist < 96 then
      a.gx = mx + bn.rand(-600, 600)
      a.gy = my + bn.rand(-600, 600)
    end
  end
  if def.flies then bn.hover(a, p) else bn.fall(a) end
  a.ang = seen and bn.atan2(ty - my, tx - mx) or mang
  if def.flies then
    a.pic = def.frames.idle
  elseif want and ((bn.tick() // 10) & 1) ~= 0 then
    a.pic = def.frames.walk_b
  else
    a.pic = def.frames.walk_a
  end
end

-- Общие хуки: проснулся, больно, погиб.
local function wake(a, def)
  a.cooldown = bn.rand(20, 60)
  bn.sound(a, def.sounds.alert)
end

local function pain(a, def, damage)
  if damage >= 6 and bn.rand(0, 9) < 6 then
    a.state = S.PAIN
    a.timer = 10
    bn.sound(a, def.sounds.pain)
  end
end

local function die(a, def)
  if def.drop and bn.rand(0, 1) ~= 0 then bn.drop(a, def.drop) end
end

-- Описание врага: данные + хуки. Движок вызывает think, wake, pain, die.
local function enemy(def)
  def.think = function(a) think(a, def) end
  def.wake = function(a) wake(a, def) end
  def.pain = function(a, damage) pain(a, def, damage) end
  def.die = function(a) die(a, def) end
  bn.actor(def)
end

enemy {
  name = "trooper",
  pic = bn.pic.TROOPER_WALK_A,           -- спрайт с этим тайлом на карте — пехотинец
  health = 30, radius = 80, height = 640 * 16, speed = 420, rep = 40,
  weapon = "hitscan", damage = { 5, 9 }, cooldown = { 50, 110 },
  frames = { idle = bn.pic.TROOPER_WALK_A, walk_a = bn.pic.TROOPER_WALK_A, walk_b = bn.pic.TROOPER_WALK_B,
             fire = bn.pic.TROOPER_FIRE, pain = bn.pic.TROOPER_PAIN, die = bn.pic.TROOPER_DIE, die_count = 4 },
  sounds = { alert = bn.snd.TROOPER_ALERT, pain = bn.snd.TROOPER_PAIN, die = bn.snd.TROOPER_DIE, shot = bn.snd.TROOPER_SHOT },
  drop = bn.pic.AMMO_PISTOL,             -- иногда роняет патроны
}

enemy {
  name = "drone",
  pic = bn.pic.DRONE,
  health = 24, radius = 80, height = 384 * 16, speed = 520, rep = 24,
  flies = true, lift = 320 * 16,         -- на карте — над полом на 320
  weapon = "projectile", projectile = bn.proj.PLASMA, shot_speed = 900, cooldown = { 70, 140 },
  frames = { idle = bn.pic.DRONE, fire = bn.pic.DRONE_FIRE, pain = bn.pic.DRONE, die = bn.pic.DRONE_DIE, die_count = 3 },
  falls = true,                          -- гибнет: падает и взрывается
  machine = true,                        -- M15.4: от попаданий искры, а не кровь
  sounds = { alert = bn.snd.DRONE_ALERT, pain = bn.snd.TROOPER_PAIN, die = bn.snd.DRONE_DIE, shot = bn.snd.DRONE_SHOT },
}

-- M15.6 (ADR-0023, DEVLOG #056): зомби из пака автора ROOFRUN — модели Tripo, клипы ARDY (z_*). Кадры ROT5 (5 ракурсов
-- + отражение) — пакет контента roofrun.tiles; голоса — из ZombieVoices пака. Стрелять не умеют — только догнать.
-- DEVLOG #059: пять видов — Office (идёт), Paramedic и YoungWoman (бегут, заметив), Soldier (крепкий, бежит, заметив),
-- Brute (тяжёлый: идёт и бросается в рывки вблизи, бьёт сверху). Любой может схватить (часть ударов — захват, как
-- GrabStruggle пака): держит и кусает в шею, отбиться — E, огонь или пинок (grab.c); отбился — зомби отлетает.
--
-- Кадры вида (rr_ztiles.py): от base — ходьба 0 (6 поз × 5 ракурсов), удар 30 (4 × 5; когти — на 3-й), боль 50,
-- крик 55, гибель 60 (7 кадров, один ракурс), бег 67 (6 × 5), захват 97 (3 × 5: держит, тянет, кусает),
-- «отброшен» 112 (2 × 5); у Office бег, захват и «отброшен» — в ZOMBIE_EXT (его первые 67 — прежние, с 2304).
local CLAW_RANGE = 230                                             -- от центра до центра, с радиусами
local CHARGE_RANGE = 3400                                          -- тяжёлый бросается в рывок ближе ~9 м
local M_WALK, M_RUN, M_CHARGE, M_GRAB, M_SHOVED = 0, 1, 2, 3, 4    -- a.mode

local function zframes(base, ext)
  ext = ext or base + 67
  return { walk = base, attack = base + 30, pain = base + 50, alert = base + 55, die = base + 60,
           run = ext, grab = ext + 30, shoved = ext + 45 }
end

local function zombie_think(a, def)
  local F, V = def.f, def.voice
  if a.cooldown > 0 then a.cooldown = a.cooldown - 1 end
  -- захват: держит и кусает (укусы, толчки игрока и конец — движок, grab.c; release — ниже)
  if a.mode == M_GRAB then
    local p, t = bn.grabbing(a)
    if not p then                        -- захват кончился без хука (игрок возродился)
      a.mode = M_WALK
      a.state = S.CHASE
      a.cooldown = 60
    else
      local tx, ty = bn.player(p)
      a.ang = bn.atan2(ty - a.y, tx - a.x)
      local u = (t + 11) % 54             -- укус — при u = 0 (тик 43, затем каждые 54)
      a.pic = F.grab + 5 * (u < 14 and 2 or (u < 34 and 0 or 1))
      bn.fall(a)
      return
    end
  end
  if a.mode == M_SHOVED then              -- отбросили: отлетает назад (движок), спотыкается
    a.timer3 = a.timer3 - 1
    a.pic = F.shoved + (a.timer3 > 18 and 0 or 5)
    bn.fall(a)
    if a.timer3 <= 0 then a.mode = M_WALK; a.timer3 = 0 end
    return
  end
  if a.state == S.PAIN then
    a.pic = F.pain
    a.timer = a.timer - 1
    if a.timer <= 0 then a.state = S.CHASE end
    return
  end
  local p = bn.target(a)
  if p < 0 then return end
  a.target = p
  local tx, ty = bn.player(p)
  local mx, my = a.x, a.y
  if ((bn.tick() + a.id) & 3) == 0 then
    if bn.sees(a, p) then a.unseen = 0; a.gx, a.gy = tx, ty; a.flags = a.flags | SEEN
    else a.flags = a.flags & ~SEEN end
  end
  local seen = (a.flags & SEEN) ~= 0
  if not seen then
    a.unseen = a.unseen + 1
    if a.unseen > SLEEP_AFTER then a.state = S.SLEEP; a.mode = M_WALK; a.timer3 = 0; a.pic = F.walk; return end
  end
  local dx, dy
  if seen then dx, dy = tx - mx, ty - my else dx, dy = a.gx - mx, a.gy - my end
  local dist = bn.isqrt(dx * dx + dy * dy)

  -- крик после пробуждения: timer2 тиков стоит и кричит
  if a.timer2 > 0 then
    a.timer2 = a.timer2 - 1
    a.ang = bn.atan2(ty - my, tx - mx)
    a.pic = F.alert
    bn.fall(a)
    return
  end
  if a.state == S.ATTACK then
    a.ang = bn.atan2(ty - my, tx - mx)
    -- 32 тика: позы удара по 8 тиков; когти — на 16-м (3-я поза)
    a.pic = F.attack + 5 * ((32 - a.timer) // 8)
    if a.timer == 16 and seen and dist <= CLAW_RANGE + 40 then
      local g = def.grab
      local roll = bn.rand(0, 99)
      if g and roll < g[1] and bn.grab(a, p, g[2], g[3]) then
        a.state = S.CHASE                -- держит: дальше — ветка захвата
        a.mode = M_GRAB
        a.pic = F.grab
        bn.sound(a, V.attack)
        return
      end
      local _, _, pz, peye, pheight = bn.player(p)
      bn.sound(a, bn.snd.ZOMBIE_BITE)
      bn.shoot(a, a.ang, bn.i32(bn.muldiv(pz - pheight * 5 // 8 - bn.eye(a), 16384, dist + 1)), bn.rand(def.damage[1], def.damage[2]))
    end
    a.timer = a.timer - 1
    if a.timer <= 0 then a.state = S.CHASE; a.cooldown = bn.rand(def.cooldown[1], def.cooldown[2]) end
    bn.fall(a)
    return
  end
  if seen and a.cooldown == 0 and dist < CLAW_RANGE then
    a.state = S.ATTACK
    a.timer = 32
    if a.mode == M_CHARGE then a.mode = M_WALK; a.timer3 = -def.charge[2] end   -- рывок кончился ударом
    bn.sound(a, V.attack)
    return
  end
  if bn.rand(0, 600) == 0 then bn.sound(a, V.idle) end   -- хрип на ходу

  -- походка: бегун, заметив, бежит; тяжёлый вблизи бросается в рывок (timer3 — тики рывка, после — отдых < 0)
  if def.runner then
    a.mode = seen and M_RUN or M_WALK
  elseif def.charge then
    if a.mode == M_CHARGE then
      a.timer3 = a.timer3 - 1
      if a.timer3 <= 0 then a.mode = M_WALK; a.timer3 = -def.charge[2] end
    else
      if a.timer3 < 0 then a.timer3 = a.timer3 + 1 end
      if seen and a.timer3 == 0 and dist < CHARGE_RANGE and dist > CLAW_RANGE * 2 then
        a.mode = M_CHARGE
        a.timer3 = def.charge[1]
        bn.sound(a, V.alert)
      end
    end
  end
  local running = a.mode == M_RUN or a.mode == M_CHARGE

  local want, mang = false, bn.atan2(dy, dx)
  if a.wander > 0 then
    a.wander = a.wander - 1
    mang = bn.ang(a.wander_ang)
    want = true
  elseif dist > (seen and 150 or 64) then
    want = true
  end
  if want then
    local hit = bn.move(a, mang, running and def.run_speed or def.speed)
    if hit and a.wander == 0 then
      a.wander = bn.rand(20, 45)
      local side = (bn.rand(0, 1) ~= 0) and 0x40000000 or 0xC0000000
      a.wander_ang = bn.i32(mang + side + bn.rand(-16, 16) * 0x1000000)
    end
    if not seen and dist < 96 then a.gx = mx + bn.rand(-600, 600); a.gy = my + bn.rand(-600, 600) end
  end
  bn.fall(a)
  a.ang = seen and bn.atan2(ty - my, tx - mx) or mang
  -- шаг: 6 поз по 9 тиков (бег — по 5), у каждого — свой сдвиг; стоит — первая поза ходьбы
  if want and running then
    a.pic = F.run + 5 * (((bn.tick() + a.id * 7) // 5) % 6)
  elseif want then
    a.pic = F.walk + 5 * (((bn.tick() + a.id * 7) // 9) % 6)
  else
    a.pic = F.walk
  end
end

-- голос вида (DEVLOG #060): звуки ролей <KIND>_IDLE, _ALERT, _ATTACK, _PAIN, _DIE (второй вариант каждого —
-- следующий номер, его подставляет приложение)
local function voice(kind)
  local S = bn.snd
  return { idle = S[kind .. "_IDLE"], alert = S[kind .. "_ALERT"], attack = S[kind .. "_ATTACK"],
           pain = S[kind .. "_PAIN"], die = S[kind .. "_DIE"] }
end

local function zombie(def)
  local V = def.voice
  def.frames = { die = def.f.die, die_count = 7 }
  def.sounds = { die = V.die }
  def.think = function(a) zombie_think(a, def) end
  def.wake = function(a)
    a.cooldown = bn.rand(10, 30)
    a.timer2 = def.runner and 28 or 40   -- крик
    bn.sound(a, V.alert)
  end
  def.pain = function(a, damage)
    if a.mode == M_GRAB or a.mode == M_SHOVED then return end      -- держит или летит — не вздрагивает
    if damage >= (def.stagger or 5) and bn.rand(0, 9) < 7 then
      a.state = S.PAIN
      a.timer = def.charge and 8 or 12
      a.timer2 = 0
      if a.mode == M_CHARGE then a.mode = M_WALK; a.timer3 = -def.charge[2] end
      bn.sound(a, V.pain)
    end
  end
  def.release = function(a, shoved)
    a.state = S.CHASE
    if shoved then
      a.mode = M_SHOVED
      a.timer3 = 36
      a.cooldown = 90
      bn.sound(a, V.pain)
    else
      a.mode = M_WALK
      a.timer3 = 0
      a.cooldown = 60
    end
  end
  def.die = function(a)
    local roll = bn.rand(0, 2)
    if def.charge then bn.drop(a, bn.pic.HEALTH)
    elseif roll == 0 then bn.drop(a, bn.pic.AMMO_PISTOL) end
  end
  bn.actor(def)
end

-- grab = { доля ударов в захват, %, толчков отбиться, урон укуса }; charge = { тиков рывка, тиков отдыха }
-- hit — рост для попадания (DEVLOG #060): пули видят зомби по росту модели (height) и радиусу radius, а не по тайлу 64;
-- голова — верхние head (Z) не дальше head_radius от оси, урон в неё ×head_mult/100 (рост и голова — по кадрам ходьбы)
local HIT = { radius = 100, head = 100 * 16, head_radius = 52, head_mult = 300 }
zombie {                                 -- Office: идёт, живучий
  name = "zombie", voice = voice("ZOMBIE"), pic = bn.pic.ZOMBIE, f = zframes(bn.pic.ZOMBIE, bn.pic.ZOMBIE_EXT),
  health = 44, radius = 80, height = 595 * 16, speed = 250, rep = 26, hit = HIT,
  damage = { 7, 11 }, cooldown = { 20, 45 }, grab = { 30, 6, 5 },
}
zombie {                                 -- Paramedic: заметив — бежит
  name = "runner", voice = voice("RUNNER"), pic = bn.pic.ZOMBIE_RUNNER, f = zframes(bn.pic.ZOMBIE_RUNNER),
  health = 34, radius = 80, height = 590 * 16, speed = 250, run_speed = 1100, runner = true, rep = 26, hit = HIT,
  damage = { 5, 8 }, cooldown = { 25, 50 }, grab = { 30, 6, 4 },
}
zombie {                                 -- YoungWoman: самая быстрая, руки вразлёт
  name = "sprinter", voice = voice("SPRINTER"), pic = bn.pic.ZOMBIE_SPRINTER, f = zframes(bn.pic.ZOMBIE_SPRINTER),
  health = 28, radius = 76, height = 595 * 16, speed = 260, run_speed = 1250, runner = true, rep = 26,
  hit = { radius = 92, head = 100 * 16, head_radius = 50, head_mult = 300 },
  damage = { 4, 7 }, cooldown = { 15, 35 }, grab = { 35, 5, 4 },
}
zombie {                                 -- Soldier: крепкий, заметив — бежит
  name = "soldier", voice = voice("SOLDIER"), pic = bn.pic.ZOMBIE_SOLDIER, f = zframes(bn.pic.ZOMBIE_SOLDIER),
  health = 80, radius = 80, height = 600 * 16, speed = 230, run_speed = 950, runner = true, rep = 26, stagger = 9,
  hit = HIT,
  damage = { 8, 12 }, cooldown = { 25, 50 }, grab = { 30, 7, 5 },
}
zombie {                                 -- Brute: тяжёлый, рывки вблизи, бьёт сверху; отбиться — 10 толчков
  name = "brute", voice = voice("BRUTE"), pic = bn.pic.ZOMBIE_BRUTE, f = zframes(bn.pic.ZOMBIE_BRUTE),
  health = 170, radius = 96, height = 690 * 16, speed = 210, run_speed = 1150, charge = { 132, 270 }, rep = 26,
  hit = { radius = 124, head = 110 * 16, head_radius = 60, head_mult = 300 },
  stagger = 16, damage = { 14, 20 }, cooldown = { 35, 60 }, grab = { 25, 10, 8 },
}


-- DEVLOG #062: ползун (OldWoman пака, клипы z_crawl_belly, z_ground_grab_leg, z_ground_bite_leg; механика — LegGrab и
-- Zombie.StartGroundGrab пака): не встаёт, ползёт на брюхе; вблизи (groundReach 1,4 м) тянется и хватает за ногу —
-- держит и кусает раз в секунду (grab.c: игрок ходит втрое медленнее, без бега и прыжка, стреляет и пинает), тащится
-- следом; вырваться — пинок (по лежачему — втрое) или удар от 8 урона, через 10 с отпускает сам; промахнулся —
-- отдыхает 1,6 с. Кадры (rr_ztiles.py, BN_PIC_ZOMBIE_CRAWLER): ползёт 0 (6 поз × 5 ракурсов), хватает 30 (3 × 5),
-- кусает 45 (3 × 5), гибель 60 (5, один ракурс — переворачивается на спину).
local GROUND_REACH = 520
local REACH_TICKS = 33                                            -- тянется к ноге 0,55 с (legGripAt пака)

local function crawler_think(a, def)
  local F, V = def.f, def.voice
  if a.cooldown > 0 then a.cooldown = a.cooldown - 1 end
  if a.mode == M_GRAB then
    local p, t = bn.grabbing(a)
    if not p then                         -- отпустил (вырвался, 10 с, игрок погиб)
      a.mode = M_WALK
      a.state = S.CHASE
      a.cooldown = 96
    else
      local tx, ty = bn.player(p)
      local dx, dy = tx - a.x, ty - a.y
      a.ang = bn.atan2(dy, dx)
      if dx * dx + dy * dy > 500 * 500 then bn.move(a, a.ang, def.drag) end   -- тащится за ногой, держит на вытянутой руке
      a.pic = F.bite + 5 * (((t + 40) // 20) % 3)                  -- укус (поза 2) — на 20-м тике, затем раз в 60
      bn.fall(a)
      return
    end
  end
  if a.mode == M_SHOVED then              -- сбит с ноги: отлетел по полу (движок), лежит
    a.timer3 = a.timer3 - 1
    a.pic = F.crawl
    bn.fall(a)
    if a.timer3 <= 0 then a.mode = M_WALK; a.timer3 = 0 end
    return
  end
  if a.state == S.PAIN then
    a.pic = F.crawl + 5 * 3
    a.timer = a.timer - 1
    if a.timer <= 0 then a.state = S.CHASE end
    return
  end
  local p = bn.target(a)
  if p < 0 then return end
  a.target = p
  local tx, ty = bn.player(p)
  local mx, my = a.x, a.y
  if ((bn.tick() + a.id) & 3) == 0 then
    if bn.sees(a, p) then a.unseen = 0; a.gx, a.gy = tx, ty; a.flags = a.flags | SEEN
    else a.flags = a.flags & ~SEEN end
  end
  local seen = (a.flags & SEEN) ~= 0
  if not seen then
    a.unseen = a.unseen + 1
    if a.unseen > SLEEP_AFTER then a.state = S.SLEEP; a.mode = M_WALK; a.pic = F.crawl; return end
  end
  local dx, dy
  if seen then dx, dy = tx - mx, ty - my else dx, dy = a.gx - mx, a.gy - my end
  local dist = bn.isqrt(dx * dx + dy * dy)
  if a.timer2 > 0 then                    -- шипит после пробуждения, приподнявшись
    a.timer2 = a.timer2 - 1
    a.ang = bn.atan2(ty - my, tx - mx)
    a.pic = F.grab
    bn.fall(a)
    return
  end
  if a.state == S.ATTACK then             -- тянется к ноге; в конце — хватает, если нога ещё рядом
    a.ang = bn.atan2(ty - my, tx - mx)
    local k = (REACH_TICKS - a.timer) // 11
    a.pic = F.grab + 5 * (k > 2 and 2 or k)
    a.timer = a.timer - 1
    if a.timer <= 0 then
      a.state = S.CHASE
      if seen and dist <= GROUND_REACH + 120 and bn.grab(a, p, 1, bn.rand(def.damage[1], def.damage[2]), true) then
        a.mode = M_GRAB
        bn.sound(a, V.attack)
      else
        a.cooldown = 96                   -- промахнулся (отошёл)
      end
    end
    bn.fall(a)
    return
  end
  if seen and a.cooldown == 0 and dist < GROUND_REACH then
    a.state = S.ATTACK
    a.timer = REACH_TICKS
    bn.sound(a, V.attack)
    return
  end
  if bn.rand(0, 700) == 0 then bn.sound(a, V.idle) end
  local want, mang = false, bn.atan2(dy, dx)
  if a.wander > 0 then
    a.wander = a.wander - 1
    mang = bn.ang(a.wander_ang)
    want = true
  elseif dist > (seen and 180 or 64) then
    want = true
  end
  if want then
    local hit = bn.move(a, mang, def.speed)
    if hit and a.wander == 0 then
      a.wander = bn.rand(30, 60)
      local side = (bn.rand(0, 1) ~= 0) and 0x40000000 or 0xC0000000
      a.wander_ang = bn.i32(mang + side + bn.rand(-16, 16) * 0x1000000)
    end
  end
  bn.fall(a)
  a.ang = seen and bn.atan2(ty - my, tx - mx) or mang
  a.pic = want and F.crawl + 5 * (((bn.tick() + a.id * 7) // 12) % 6) or F.crawl
end

local CR = bn.pic.ZOMBIE_CRAWLER
do
  local def = {
    name = "crawler", voice = voice("CRAWLER"), pic = CR,
    f = { crawl = CR, grab = CR + 30, bite = CR + 45, die = CR + 60 },
    health = 30, radius = 80, height = 260 * 16, speed = 150, drag = 330, rep = 26, low = true,
    hit = { radius = 130 },
    damage = { 3, 5 }, cooldown = { 30, 60 },
  }
  local V = def.voice
  def.frames = { die = def.f.die, die_count = 5 }
  def.sounds = { die = V.die }
  def.think = function(a) crawler_think(a, def) end
  def.wake = function(a)
    a.cooldown = bn.rand(10, 30)
    a.timer2 = 30                         -- шипит
    bn.sound(a, V.alert)
  end
  def.pain = function(a, damage)
    if a.mode == M_GRAB or a.mode == M_SHOVED then return end
    if damage >= 5 and bn.rand(0, 9) < 6 then
      a.state = S.PAIN
      a.timer = 10
      a.timer2 = 0
      bn.sound(a, V.pain)
    end
  end
  def.release = function(a, shoved)
    a.state = S.CHASE
    a.mode = shoved and M_SHOVED or M_WALK
    a.timer3 = shoved and 40 or 0
    a.cooldown = shoved and 110 or 96
    if shoved then bn.sound(a, V.pain) end
  end
  def.die = function(a)
    if bn.rand(0, 2) == 0 then bn.drop(a, bn.pic.AMMO_PISTOL) end
  end
  bn.actor(def)
end
