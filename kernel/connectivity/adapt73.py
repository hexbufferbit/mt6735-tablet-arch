import re,os,sys
B='port/drivers/misc/mediatek/connectivity/'
L=B+'wlan/gen2/os/linux/'
def rd(p): return open(p,encoding='latin1').read()
def wr(p,s): open(p,'w',encoding='latin1').write(s)
def ed(p,*rs):
    s=rd(p)
    for a,b in rs:
        assert a in s,(p,a[:80]); s=s.replace(a,b)
    wr(p,s)
# net_device -> wireless_dev callbacks
def wdev(cf,hf,names,var):
    c=rd(cf);h=rd(hf)
    for n in names:
        v=var.get(n,'ndev')
        pat=re.compile(r'(?m)^((?:int )?'+n+r'\([^{;]*?)struct net_device \*'+v+r'\b([^{;]*?)\)\s*(?://[^\n]*\n)?\s*\{')
        c,k=pat.subn(lambda m:m[1]+'struct wireless_dev *wdev'+m[2]+')\n{\n\tstruct net_device *'+v+' __maybe_unused = wdev ? wdev->netdev : NULL;',c)
        assert k==1,(n,'c',k)
        pat=re.compile(r'(?m)^((?:int )?'+n+r'\([^{;]*?)struct net_device \*'+v+r'\b')
        h,k=pat.subn(lambda m:m[1]+'struct wireless_dev *wdev',h); assert k==1,(n,'h',k)
    wr(cf,c);wr(hf,h)
A='mtk_cfg80211_';P='mtk_p2p_cfg80211_'
wdev(L+'gl_cfg80211.c',L+'include/gl_cfg80211.h',[A+x for x in('add_key','get_key','del_key','set_default_mgmt_key','get_station','change_station','add_station','del_station')],{A+'set_default_mgmt_key':'netdev'})
wdev(L+'gl_p2p_cfg80211.c',L+'include/gl_p2p_ioctl.h',[P+x for x in('add_key','get_key','del_key','get_station','del_station')],{P+'del_station':'dev'})
# cookies are now chosen by cfg80211
for cf,hf,g in((L+'gl_cfg80211.c',L+'include/gl_cfg80211.h','prGlueInfo'),(L+'gl_p2p_cfg80211.c',L+'include/gl_p2p_ioctl.h','prGlueP2pInfo')):
    ed(cf,('unsigned int duration, u64 *cookie)','unsigned int duration, u64 cookie, const u8 *rx_addr)'),('u64 *cookie)','u64 cookie)'),
       (' || (cookie == NULL)',''),('\t\t*cookie = %s->u8Cookie++;\n'%g,''),('u8Cookie = *cookie;','u8Cookie = cookie;'))
    ed(hf,('unsigned int duration, u64 *cookie)','unsigned int duration, u64 cookie, const u8 *rx_addr)'),('u64 *cookie)','u64 cookie)'))
p=L+'gl_p2p_cfg80211.c';h=L+'include/gl_p2p_ioctl.h'
ed(p,('set_wiphy_params(struct wiphy *wiphy, u32 changed)','set_wiphy_params(struct wiphy *wiphy, int radio_idx, u32 changed)'),
 ('struct net_device *dev, struct cfg80211_beacon_data *info)\n{','struct net_device *dev, struct cfg80211_ap_update *update)\n{\n\tstruct cfg80211_beacon_data *info = update ? &update->beacon : NULL;'),
 ('				 enum nl80211_tx_power_setting type, int mbm)','				 int radio_idx, enum nl80211_tx_power_setting type, int mbm)'),
 ('				 int *dbm)','				 int radio_idx, unsigned int link_id, int *dbm)'),
 ('mtk_p2p_cfg80211_set_channel(wiphy, chandef)','mtk_p2p_cfg80211_set_channel(wiphy, dev, chandef)'),
 ('set_channel(IN struct wiphy *wiphy,\n','set_channel(IN struct wiphy *wiphy, struct net_device *dev,\n'))
ed(h,('set_wiphy_params(struct wiphy *wiphy, u32 changed)','set_wiphy_params(struct wiphy *wiphy, int radio_idx, u32 changed)'),
 ('struct net_device *dev, struct cfg80211_beacon_data *info)','struct net_device *dev, struct cfg80211_ap_update *update)'),
 ('struct wireless_dev *wdev, enum nl80211_tx_power_setting type','struct wireless_dev *wdev, int radio_idx, enum nl80211_tx_power_setting type'),
 ('struct wireless_dev *wdev, int *dbm)','struct wireless_dev *wdev, int radio_idx, unsigned int link_id, int *dbm)'),
 ('set_channel(struct wiphy *wiphy, struct cfg','set_channel(struct wiphy *wiphy, struct net_device *dev, struct cfg'))
ed(L+'gl_p2p_kal.c',('_sta(prGlueInfo->prP2PInfo->prDevHandler,','_sta(prGlueInfo->prP2PInfo->prDevHandler->ieee80211_ptr,'))
ed(L+'gl_init.c',('sa_data_min','sa_data'))
# wakeup sources, timers
ed(L+'include/gl_kal.h',('		if( (*(_prWakeLock) = wakeup_source_create(_pcName)) ) \\\n			wakeup_source_add(*(_prWakeLock)); \\\n','		*(_prWakeLock) = wakeup_source_register(NULL, _pcName); \\\n'),
 ('		wakeup_source_remove(*(_prWakeLock)); \\\n		wakeup_source_destroy(*(_prWakeLock)); \\\n','		wakeup_source_unregister(*(_prWakeLock)); \\\n'))
S=B+'common/conn_soc/'
ed(S+'mt6735/wmt_plat_alps.c',('	if((wmtWakeLock = wakeup_source_create("wmtFuncCtrl")))\n		wakeup_source_add(wmtWakeLock);','	wmtWakeLock = wakeup_source_register(NULL, "wmtFuncCtrl");'),
 ('	wakeup_source_remove(wmtWakeLock);\n	wakeup_source_destroy(wmtWakeLock);','	wakeup_source_unregister(wmtWakeLock);'))
ed(S+'linux/pub/osal.c',('	if((pLock->wake_lock = wakeup_source_create(pLock->name)))\n		wakeup_source_add(pLock->wake_lock);','	pLock->wake_lock = wakeup_source_register(NULL, pLock->name);'),
 ('	wakeup_source_remove(pLock->wake_lock);\n	wakeup_source_destroy(pLock->wake_lock);','	wakeup_source_unregister(pLock->wake_lock);'))
ed(S+'linux/pub/stp_chrdev_bt.c',('set_bit(HCI_QUIRK_BROKEN_ERR_DATA_REPORTING, &mtk_hci.hdev->quirks);','hci_set_quirk(mtk_hci.hdev, HCI_QUIRK_BROKEN_ERR_DATA_REPORTING);'))
for r,_,fs in os.walk('port/drivers/misc/mediatek'):
    for f in fs:
        if f.endswith(('.c','.h')):
            q=os.path.join(r,f);s=rd(q);n=re.sub(r'\bdel_timer(_sync)?\(',r'timer_delete\1(',re.sub(r'\bfrom_timer\(','timer_container_of(',s))
            if n!=s: wr(q,n)
# platform remove returns void
q=S+'mt6735/mtk_wcn_consys_hw.c';s=rd(q)
s=re.sub(r'static INT32 (mtk_wmt_remove)\(',r'static void \1(',s)
m=re.search(r'static void mtk_wmt_remove\(struct platform_device \*\w+\)\n\{.*?\n\}',s,re.S);assert m
s=s[:m.start()]+re.sub(r'\n\treturn 0;','',m[0])+s[m.end():]
wr(q,s)
mk='port/drivers/misc/mediatek/Makefile'
s=rd(mk)
if 'subdir-ccflags' not in s: wr(mk,'subdir-ccflags-y += -Wno-missing-prototypes -Wno-missing-declarations\n'+s)
