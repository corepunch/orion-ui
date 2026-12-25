-- Optional operator-side eBay changed-order feed. No background scheduling,
-- posting, provider writes, credential selection from responses, or order/label
-- side effects. Keep this out of the signed application's default pull path.
return function(api,ebay,json)
  local changes={}
  local MIN=946684800 -- supported start in 2000, not a provider retention claim
  local function id(value)
    return type(value)=="string" and #value<=512 and value:match("^[!-~]+$")
  end
  local function stamp(s)
    assert(type(s)=="string","invalid provider modification time")
    local head,frac=s:match("^(%d%d%d%d%-%d%d%-%d%dT%d%d:%d%d:%d%d)%.(%d+)Z$")
    if not head then head=s:match("^(%d%d%d%d%-%d%d%-%d%dT%d%d:%d%d:%d%d)Z$");frac="" end
    assert(head and #frac<=3 and api.valid_utc_second(head.."Z"),"invalid provider modification timestamp")
    return head.."."..frac..("0"):rep(3-#frac).."Z"
  end
  local function utc(n)return assert(os.date("!%Y-%m-%dT%H:%M:%SZ",n),"bad UTC window") end
  function changes.capture(state,options,clock,request)
    assert(type(options)=="table","expected change-pull options")
    local accept={account=true,environment=true,seller_user_id=true,initial_from_epoch=true,adopt_existing=true,page_size=true,max_pages=true}
    for k in pairs(options) do assert(accept[k],"unknown change-pull option; never place credentials in this file") end
    assert(id(options.seller_user_id),"set the expected eBay identity userId (not an alias)")
    assert(options.adopt_existing==nil or type(options.adopt_existing)=="boolean","invalid adoption flag")
    local from=options.initial_from_epoch
    assert(math.type(from)=="integer" and from>=MIN and math.type(clock)=="integer" and clock>=from,"invalid initial UTC epoch")
    local opts=api.options({account=options.account,environment=options.environment,mode="orders",
      page_size=options.page_size,max_pages=options.max_pages},json)
    local scope="ebay/"..opts.environment.."/"..opts.account
    local prior=state.ebay_checkpoint
    assert(not state.scope or state.scope==scope,"different prior marketplace account; not fetched")
    assert(prior or not state.scope or options.adopt_existing,"review existing offline work and explicitly adopt it before binding")
    if prior then assert(prior.scope==scope and prior.principal==options.seller_user_id and prior.start==from,
      "checkpoint account, environment or initial boundary differs") end
    -- Leave recent changes to settle, reread the previous hour, and never jump
    -- over a gap. 30 days is an intentional backfill guard, not an eBay SLA.
    local edge=prior and prior.through or from
    assert(clock-edge<=30*86400,"checkpoint is over 30 days behind; reconcile manually, never skip the missing period")
    local till=math.min(clock-900,edge+86400)
    assert(till>edge,"nothing safely past the previous boundary yet; try later")
    opts.from=utc(math.max(from,edge-3600));opts.until_date=utc(till)
    local host=opts.environment=="production" and "apiz.ebay.com" or "apiz.sandbox.ebay.com"
    local who=request({method="GET",url="https://"..host.."/commerce/identity/v1/user"})
    assert(type(who)=="table" and who.userId==options.seller_user_id,"authenticated eBay account differs from the configured seller")
    local feed,raw_stamps=ebay.fetch_modified(opts,request)
    assert(#feed.warnings==0,"eBay returned a warning; review without advancing")
    local snap=api.snapshot("ebay",opts,request,{fetch=function()return feed end},json)
    local stamps={}
    for _,row in ipairs(snap.orders) do
      local v=stamp(raw_stamps[row.id])
      assert(v>=stamp(opts.from) and v<=stamp(opts.until_date),"provider returned order outside requested modification window")
      stamps[row.id]=v
    end
    return {snapshot=snap,stamps=stamps,previous=prior,observed=clock,adopt=options.adopt_existing,
      checkpoint={kind="ebay-lastmodified-v1",scope=scope,principal=who.userId,start=from,through=till}}
  end
  return changes
end
