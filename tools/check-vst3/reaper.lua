-- Runs in a separate REAPER instance with a fresh resource directory.
local r = reaper
local dir, phase = os.getenv("CHECK_DIR"), os.getenv("CHECK_PHASE")
if not dir or r.GetResourcePath() ~= dir then return end
local f = assert(io.open(dir.."/"..phase..".txt", "w"))
local function log(...)
  local out = {}
  for i=1,select("#",...) do out[i] = tostring(select(i,...)) end
  f:write(table.concat(out, " "), "\n")
  f:flush()
end
local wait = coroutine.yield
local function track() return assert(r.GetTrack(0,0), "missing track") end
local function lane(k) return r.GetFXEnvelope(track(),0,k,false) end
local function value(k) return r.TrackFX_GetParamNormalized(track(),0,k) end
local function near(a,b) return math.abs(a-b)<0.00001 end
local function project(name) return dir.."/"..name..".rpp" end
local function load(name)
  assert(r.file_exists(project(name)))
  r.Main_openProject("noprompt:"..project(name))
end
local function save(name)
  assert(r.GetPlayState()==0 and not r.file_exists(project(name)))
  r.Main_SaveProjectEx(0,project(name),8)
  assert(r.file_exists(project(name)))
  log("saved",name)
end
local function inspect()
  local t=track()
  local ok,ident=r.TrackFX_GetNamedConfigParm(t,0,"fx_ident")
  log("instance",ident)
  assert(ok and ident:find(os.getenv("CHECK_CID"),1,true), "wrong processor")
  assert(ident:find(os.getenv("CHECK_BUNDLE").."<",1,true)==1, "wrong bundle")
  assert(r.TrackFX_GetEnabled(t,0) and not r.TrackFX_GetOffline(t,0), "inactive")
  for k=0,r.TrackFX_GetNumParams(t,0)-1 do
    local _,key=r.TrackFX_GetParamIdent(t,0,k,"")
    if key:match(":(%d+)$")==os.getenv("CHECK_PARAM") then return k end
  end
  error("no matching parameter ID")
end
local function add()
  local name
  for i=0,100000 do
    local ok,n,path=r.EnumInstalledFX(i)
    if not ok then break end
    if path==os.getenv("CHECK_BUNDLE") then name=n;break end
  end
  assert(name, "bundle absent from scan")
  log("scan",name)
  r.GetSetProjectInfo(0,"PROJECT_SRATE",48000,true)
  r.GetSetProjectInfo(0,"PROJECT_SRATE_USE",1,true)
  r.InsertTrackAtIndex(0,true)
  local t=track()
  r.SetOnlyTrackSelected(t)
  r.SetEditCurPos(0,false,false)
  assert(r.TrackFX_AddByName(t,name,false,-1)==0,"load failed")
  if os.getenv("CHECK_KIND")=="instrument" then
    local item=assert(r.CreateNewMIDIItemInProj(t,0,3,false))
    local take=assert(r.GetActiveTake(item))
    local function pos(s) return r.MIDI_GetPPQPosFromProjTime(take,s) end
    assert(r.MIDI_InsertNote(take,false,false,pos(.125),pos(2.625),0,69,96,false))
    r.MIDI_Sort(take)
  else
    r.InsertMedia(dir.."/input.wav",0)
    assert(r.CountTrackMediaItems(t)==1,"missing input")
  end
  local k=inspect()
  local initial=value(k)
  local target=near(initial,.625) and .375 or .625
  assert(r.TrackFX_SetParamNormalized(t,0,k,target))
  r.TrackFX_EndParamEdit(t,0,k)
  wait(.8) -- let the host process the edit before saving while stopped
  assert(near(value(k),target), "edit rejected")
  local state=assert(io.open(dir.."/knob","w"))
  state:write(string.format("%.17g",value(k)))
  state:close()
  log("edited",value(k))
  assert(not lane(k))
  save("knob")
  r.SetTrackAutomationMode(t,1)
  local e=assert(r.GetFXEnvelope(t,0,k,true))
  r.DeleteEnvelopePointRange(e,-1,4)
  for i,v in ipairs({.25,.75,.5}) do
    assert(r.InsertEnvelopePoint(e,i-1,v,1,0,false,true))
  end
  r.Envelope_SortPoints(e)
  r.UpdateArrange()
  wait(.5)
  save("automation")
end
local function render(label)
  local name=phase.."-"..label
  for key,v in pairs({SETTINGS=0,BOUNDSFLAG=0,STARTPOS=0,ENDPOS=3,SRATE=48000,
                      CHANNELS=2,ADDTOPROJ=0,TAILFLAG=0,DITHER=0}) do
    r.GetSetProjectInfo(0,"RENDER_"..key,v,true)
  end
  r.GetSetProjectInfo_String(0,"RENDER_FILE",dir,true)
  r.GetSetProjectInfo_String(0,"RENDER_PATTERN",name,true)
  r.GetSetProjectInfo_String(0,"RENDER_FORMAT","ZXZhdyAAAQ==",true)
  r.Main_OnCommand(42230,0)
  wait(.5)
  assert(r.file_exists(dir.."/"..name..".wav"),"no WAV")
  log("render",name)
end
local function run()
  local _,mode=r.GetAudioDeviceInfo("MODE","")
  log("host",r.GetAppVersion(),mode)
  assert(mode=="Dummy Audio" and r.CountTracks(0)==0,"need dummy and empty session")
  if phase=="save" then add() end
  load("knob")
  local k=inspect()
  local state=assert(io.open(dir.."/knob"))
  local expected=tonumber(state:read("*a"))
  state:close()
  log("recalled",value(k),expected)
  assert(not lane(k) and near(value(k),expected),"stopped value changed on reopen")
  wait(.4)
  render("knob")
  load("automation")
  k=inspect()
  local e=assert(lane(k))
  assert(r.CountEnvelopePoints(e)==3,"lost automation")
  for i,v in ipairs({.25,.75,.5}) do
    local ok,t,y,shape=r.GetEnvelopePoint(e,i-1)
    assert(ok and near(t,i-1) and near(y,v) and shape==1,"automation changed")
  end
  wait(.4)
  render("automation")
  r.SetEditCurPos(0,false,false)
  r.OnPlayButton()
  local deadline=r.time_precise()+8
  for i,v in ipairs({.25,.75,.5}) do
    -- defer() runs on the UI thread. Sample inside the step, away from
    -- automation look-ahead and the return to the edit cursor on stop.
    local pos
    repeat
      wait(.01)
      pos=r.GetPlayPosition()
    until pos>=i-.8 or r.time_precise()>deadline
    local actual=value(k)
    log("playing",pos,actual,v)
    assert(r.GetPlayState()==1 and pos>=i-.8 and pos<i-.1,"missed playback observation window")
    assert(near(actual,v),"automation did not play")
  end
  r.OnStopButton()
  log("complete")
end
local co=coroutine.create(run)
local due=0
local function step()
  if r.time_precise()<due then r.defer(step);return end
  local ok,t=coroutine.resume(co)
  if not ok then log("ERROR",t) end
  if not ok or coroutine.status(co)=="dead" then
    if r.GetPlayState()~=0 then r.OnStopButton() end
    if r.IsProjectDirty(0)~=0 then load("blank") end
    f:close()
    r.defer(function() r.Main_OnCommand(40004,0) end)
  else
    due=r.time_precise()+t
    r.defer(step)
  end
end
r.defer(step)
