-- Fills the month grid; runs again only when the date or the layout changes
local last
local mode = 0                                  -- 1: small, beside the music card
function Layout(m) mode = m; last = nil; Update() end
function Update()
  local t = os.date('*t')
  local key = t.year * 10000 + t.month * 100 + t.day
  if key == last then return key end
  last = key
  local first = os.date('*t', os.time{year=t.year, month=t.month, day=1, hour=12})
  local offset = (first.wday + 5) % 7           -- Monday = 0
  local days = os.date('*t', os.time{year=t.year, month=t.month+1, day=0, hour=12}).day
  local six = offset + days > 35
  local x0, dx, y0, dy, size, head, r = 172, 30, 466, six and 17 or 20, 9.375, 445, 10
  if mode == 1 then x0, dx, y0, dy, size, head, r = 221, 22.3, 478, six and 15.5 or 18.5, 8, 460, 8.3 end
  local function set(name, option, value) SKIN:Bang('!SetOption', name, option, value) end
  local function units(v) return '(' .. v .. '*#S#)' end
  for i = 0, 6 do
    set('H' .. i, 'X', units(x0 + dx*i)); set('H' .. i, 'Y', units(head))
    set('H' .. i, 'FontSize', units(mode == 1 and 7 or 8.25))
  end
  for i = 0, 41 do
    local d = i - offset + 1
    local name = 'D' .. i
    set(name, 'Text', (d >= 1 and d <= days) and tostring(d) or '')
    set(name, 'FontColor', d == t.day and '255,255,255' or SKIN:GetVariable('Ink'))
    set(name, 'X', units(x0 + dx*(i % 7))); set(name, 'Y', units(y0 + dy*math.floor(i/7))); set(name, 'FontSize', units(size))
  end
  local n = t.day + offset - 1
  set('Today', 'X', units(x0 + dx*(n % 7) - r)); set('Today', 'Y', units(y0 + dy*math.floor(n/7) - r))
  set('Today', 'Shape', ('Ellipse (%s*#S#),(%s*#S#),(%s*#S#) | Fill Color 240,64,72 | StrokeWidth 0'):format(r, r, r))
  set('LCal2', 'X', units(mode == 1 and 288 or 194))
  return key
end
