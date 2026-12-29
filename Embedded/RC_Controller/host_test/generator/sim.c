#include <setjmp.h>
#include <math.h>
#include "generator.c"
systime_t sim_now=1; int main_id=0; bool sim_timeout=false; char sim_senaste[200]; int sim_antal_vagras=0; bool sim_tyst=false;
// Förluster i motor + Maxim+ vid bromsning: batteriström = motorström · duty · sim_verk (prov 18/11: 0,87)
static float sim_verk=0.87f; static bool sim_status4=false;
static jmp_buf jb; static int steg_kvar;
// Honda + Goldenmotor-modell
static float rpm=0, cmd_crank=0, cmd_brake=0; static bool kill_open=false, kan_tanda=true, can_tyst=false;
static float tand_tid=0, tand_krav=0.4f; /* sekunder vevning innan den tänder (kall Honda utan choke: längre) */ static bool gar=false; static uint32_t cmd_tid=0;
static can_status_msg st={.id=GEN_VESC_ID,.v_in=51.0f};
static bool tyst5=false, rela_fast=false;
// Batteriets inre resistans (30.32): >0 ger v_in = sim_ocv + sim_R · laddström (prov 18/11: ca 0,065 Ω)
static float sim_R=0, sim_ocv=51; // STATUS 5 tyst; reläet fastbränt (stoppkabeln jordas inte)
// 31.7: en drivnings-VESC (ID 125) som drar sim_driv_a ur batteriet när sim_driv är på
static can_status_msg drv={.id=125}; static bool sim_driv=false, sim_driv_status4=false; static float sim_driv_a=0;
// 31.8: drivnings-VESC:ens CAN-status kan släpa efter verkligheten (sim_driv_lagg_ms)
static float sim_driv_lagg_ms=0, sim_driv_rapp=0, sim_driv_mal=0; static systime_t sim_driv_byte=0; static float sim_v_extra=0;
// 31.9: spänningen (STATUS 5) kan höras senare än strömmen: sim_v_lagg varv à 20 ms. sim_plan körs varje varv.
static int sim_v_lagg=0; static float sim_v_hist[32]; static unsigned sim_v_n=0; static float sim_v_max=0; static void (*sim_plan)(void)=0;
can_status_msg *comm_can_get_status_msg_id(int id){ if(id==125) return &drv; if(id!=GEN_VESC_ID) return 0; return &st; }
can_status_msg *comm_can_get_status_msg_index(int i){ if(i==0) return &st; if(i==1) return &drv; return 0; }
void comm_can_transmit_eid(uint32_t id,uint8_t*d,uint8_t l){ (void)l; int32_t i=0; float a=buffer_get_int32(d,&i)/1000.0f;
  int cmd=id>>8; cmd_tid=sim_now; if(cmd==1){cmd_crank=a;cmd_brake=0;} else {cmd_brake=a;cmd_crank=0;} }
void comm_can_transmit_sid(uint32_t id,uint8_t*d,uint8_t l){ (void)id;(void)l; kill_open=rela_fast||d[1]==1; }
static void fysik(float dt){
  if(sim_now-cmd_tid>1000*SIM_TICK_PER_MS){cmd_crank=cmd_brake=0;} // VESC-timeout 1 s
  if(!kill_open) gar=false;
  if(!gar && kill_open && kan_tanda && rpm>300){ tand_tid+=dt; if(tand_tid>tand_krav) gar=true; } else if(!gar) tand_tid=0;
  float mal;
  if(gar) mal=3000.0f - cmd_brake*8.0f; // regulator, last drar ned
  else mal=cmd_crank*10.0f;             // vevvarv ~ 10 rpm/A
  if(gar && mal<1400) mal=1400;
  float k = gar?2.0f:3.0f; rpm += (mal-rpm)*k*dt; if(rpm<0)rpm=0;
  if(!can_tyst){ st.rx_time=sim_now; if(!tyst5) st.rx_time_5=sim_now; st.rpm=rpm*4.0f; st.current= gar? -cmd_brake : cmd_crank; st.duty= gar? 0.6f : 0.2f;
    if(sim_status4){ st.rx_time_4=sim_now; st.current_in= gar? -cmd_brake*st.duty*sim_verk : cmd_crank*st.duty/sim_verk; } }
  if(sim_driv_a!=sim_driv_mal){ sim_driv_mal=sim_driv_a; sim_driv_byte=sim_now; }
  if(sim_now-sim_driv_byte >= (systime_t)(sim_driv_lagg_ms*SIM_TICK_PER_MS)) sim_driv_rapp=sim_driv_mal;
  if(sim_driv){ drv.rx_time=sim_now; drv.duty=0.8f; drv.current=sim_driv_rapp/drv.duty; if(sim_driv_status4){ drv.rx_time_4=sim_now; drv.current_in=sim_driv_rapp; } }
  if(sim_R>0) st.v_in = sim_ocv + sim_v_extra + sim_R*((gar? cmd_brake*st.duty*sim_verk : 0.0f) - (sim_driv? sim_driv_a : 0.0f));
  if(sim_R>0){ if(st.v_in>sim_v_max) sim_v_max=st.v_in; sim_v_hist[sim_v_n%32]=st.v_in; int l=sim_v_n<(unsigned)sim_v_lagg?(int)sim_v_n:sim_v_lagg; st.v_in=sim_v_hist[(sim_v_n-l)%32]; sim_v_n++; }
}
void chThdSleepMilliseconds(int ms){ if(sim_plan) sim_plan(); fysik(ms/1000.0f); sim_now+=ms*SIM_TICK_PER_MS; if(--steg_kvar<=0) longjmp(jb,1); }
static void kor(float sek){ steg_kvar=(int)(sek*50+0.5f); if(!setjmp(jb)) gen_thread(0); }
// Ett varv i tråden (kor() börjar tråden om, och den sover först i varje varv)
static void varv(void){ steg_kvar=2; if(!setjmp(jb)) gen_thread(0); }
static float batt(void){ return cmd_brake*st.duty*sim_verk; }  // laddström in i batteriet i modellen
static void rapport(const char*t){ printf("  => %s: lage=%s fel=%s rpm=%.0f kill_oppen=%d gar=%d\n",t,lage_namn(m_lage),fel_namn(m_fel),rpm,kill_open,gar); }
static void nollstall(void){ m_lage=GEN_AV; m_fel=GEN_FEL_INGET; rpm=0; gar=false; kan_tanda=true; tand_krav=0.4f; can_tyst=false; tyst5=false; rela_fast=false; sim_R=0; st.v_in=51; m_auto=false; sim_timeout=false; m_vill_start=m_vill_stopp=false; memset(m_vila_max,0,sizeof(m_vila_max)); sim_driv=false; sim_driv_status4=false; sim_driv_lagg_ms=0; sim_driv_a=0; sim_driv_mal=0; sim_driv_rapp=0; sim_v_extra=0; sim_v_lagg=0; sim_v_n=0; sim_plan=0; m_pi_vakt=m_pi_borta=false; drv.rx_time=0; drv.rx_time_4=0; kor(0.5);}
// 31.9: laddning 30 A med 40 A drivning; lasten släpps efter pl_slapp ms och batteriet faller bort efter pl_bort ms (<0 = aldrig)
static systime_t pl_t0=0, pl_fel=0; static int pl_slapp=-1, pl_bort=-1; static float pl_dv=2.5f;
static void hopp_plan(void){ int ms=(int)((sim_now-pl_t0)/SIM_TICK_PER_MS);
  if(pl_slapp>=0&&ms>=pl_slapp) sim_driv_a=0; if(pl_bort>=0&&ms>=pl_bort) sim_v_extra=pl_dv;
  if(!pl_fel&&m_fel!=GEN_FEL_INGET) pl_fel=sim_now; }
// Tid (ms) från batteribortfallet (utan bortfall: från lasten släpptes) till felet, -1 = inget fel
static int hopp_prov(int v_lagg,int i_lagg_ms,int slapp_ms,int bort_ms){
  nollstall(); m_varm_vila_min=0; m_varm_min=0; m_mal_pct=0; sim_status4=true; sim_R=0.065f; sim_ocv=49.5f; /* under maxspanning även efter bortfallet: det är hoppet som provas */ sim_driv=true; sim_driv_a=40.0f; sim_v_lagg=v_lagg; sim_driv_lagg_ms=i_lagg_ms;
  generator_start(); kor(30); pl_t0=sim_now; pl_fel=0; pl_slapp=slapp_ms; pl_bort=bort_ms; sim_v_max=0; sim_plan=hopp_plan; kor(3); sim_plan=0;
  return pl_fel? (int)((pl_fel-pl_t0)/SIM_TICK_PER_MS)-(bort_ms>=0?bort_ms:slapp_ms) : -1; }
// 31.9: Pi:n skickar något varje sekund (livssignal eller annat)
static bool pi_livs=true; static int pi_n=0; static void pi_plan(void){ if(pi_n++%50==0) generator_pi_hord(pi_livs); }
int main(void){
  int fel=0; const float ladd_std=m_ladd_a, full_std=m_full_v, trappa_std=m_trappa_v;
  printf("TEST 0: grundvärden (31.3): full 54,2 V, nedtrappning 0,6 V, laddström 30 A, körtak 0,75\n");
  printf("    full %.1f, trappa %.1f, ladd %.0f, tak %.2f\n", m_full_v, m_trappa_v, m_ladd_a, m_tak);
  if(fabsf(m_full_v-54.2f)>0.001f||fabsf(m_trappa_v-0.6f)>0.001f||fabsf(m_ladd_a-30.0f)>0.001f||fabsf(m_tak-0.75f)>0.001f) { printf("    FEL grundvärden\n"); fel++; }
  printf("TEST 1: normal start -> laddar -> stopp\n"); nollstall();
  generator_start(); kor(8); rapport("efter 8 s"); if(m_lage!=GEN_LADDAR||!gar) fel++;
  printf("    drivfaktor under laddning = %.2f\n", generator_effekt_faktor()); if(generator_effekt_faktor()!=0.75f) fel++;
  generator_stopp(); kor(6); rapport("efter stopp"); if(m_lage!=GEN_AV||gar||kill_open) fel++;
  printf("TEST 2: Hondan tänder inte\n"); nollstall(); kan_tanda=false;
  generator_start(); kor(25); rapport("efter 25 s"); if(m_lage!=GEN_STOPPAD_FEL||m_fel!=GEN_FEL_STARTADE_INTE||kill_open) fel++;
  generator_stopp(); kor(0.5); rapport("kvitterat"); if(m_lage!=GEN_AV) fel++;
  printf("TEST 3: CAN tystnar under laddning\n"); nollstall(); generator_start(); kor(8); can_tyst=true; kor(1.5); rapport("CAN tyst"); if(m_fel!=GEN_FEL_CAN||kill_open) fel++;
  kor(4); rapport("4 s senare"); if(gar) fel++;
  printf("TEST 4: nödstopp mitt i vevningen\n"); nollstall(); generator_start(); kor(0.6); generator_nodstopp(); rapport("direkt efter nödstopp (kabel)"); if(kill_open) fel++; kor(0.1); rapport("efter ett varv"); if(kill_open||m_fel!=GEN_FEL_NODSTOPP) fel++;
  kor(3); rapport("3 s senare"); if(gar||m_lage!=GEN_STOPPAD_FEL) fel++;
  printf("TEST 4b: start vägras medan nödstoppet är intryckt\n"); nollstall(); generator_nodstopp(); kor(0.1); generator_auto(true); if(m_auto) fel++; generator_start(); kor(0.5); rapport("start under nödstopp"); if(m_lage==GEN_VEVAR||kill_open) fel++;
  sim_now+=2000*SIM_TICK_PER_MS; generator_start(); kor(1); rapport("start 2 s efter nödstopp"); if(m_lage!=GEN_VEVAR&&m_lage!=GEN_KOLLAR) fel++;
  printf("TEST 5: Maxim+ hörs inte vid start\n"); nollstall(); can_tyst=true; st.rx_time=0; sim_now+=5000*SIM_TICK_PER_MS; generator_start(); kor(1); rapport("start utan CAN"); if(m_fel!=GEN_FEL_CAN||kill_open) fel++;
  printf("TEST 6: batteri fullt stoppar (spänningen stiger sakta)\n"); nollstall(); m_full_v=53; generator_start(); kor(8);
  for(int i=0;i<25;i++){ st.v_in+=0.1f; kor(0.2f); } kor(6); rapport("53 V"); if(m_lage!=GEN_AV||gar||m_fel!=GEN_FEL_INGET) fel++; m_full_v=full_std; st.v_in=51;
  printf("TEST 7: ingen kontakt med föraren (tapp 2 s)\n"); nollstall(); m_tapp_s=2; generator_start(); kor(8); sim_timeout=true; kor(9); rapport("tappad länk"); if(gar||m_fel!=GEN_FEL_INGEN_KONTAKT) fel++; m_tapp_s=120;
  printf("TEST 8: automatik startar under 48 V\n"); nollstall(); m_start_v=48; st.v_in=47; generator_auto(true); kor(8); if(m_lage!=GEN_AV) fel++; kor(32); rapport("auto efter 30 s under"); if(m_lage!=GEN_LADDAR) fel++; m_start_v=0; st.v_in=51;
  printf("TEST 8b: kort spänningsdipp (gaspådrag) startar inte\n"); nollstall(); m_start_v=49.5; st.v_in=48; generator_auto(true); kor(10); st.v_in=51; kor(1); st.v_in=48; kor(25); rapport("dipp"); if(m_lage!=GEN_AV) fel++; st.v_in=51; m_start_v=0;
  printf("TEST 9 (32.0): grundvärdena: 1 min utan laddning, sedan rampas strömmen upp\n"); nollstall(); if(m_varm_vila_min!=1.0f||m_varm_min!=0.0f) fel++;
  generator_start(); { int s1=0; while(m_lage!=GEN_LADDAR&&s1<20){ kor(1); s1++; } } kor(55); printf("    55 s: batteriström %.1f A\n", batt()); if(m_lage!=GEN_LADDAR||fabsf(batt())>0.05f) fel++;
  kor(8); printf("    63 s: batteriström %.1f A (på väg upp)\n", batt()); if(batt()<0.5f||batt()>m_ladd_a-1.0f) fel++;
  kor(17); printf("    80 s: batteriström %.1f A\n", batt()); if(fabsf(batt()-m_ladd_a)>0.05f||m_fel!=GEN_FEL_INGET) fel++; generator_stopp(); kor(6);
  m_varm_min=5; m_varm_vila_min=5;
  printf("TEST 9a: vinterstart: först ingen laddning (varmvila), sedan låg ström, sedan full\n"); nollstall(); generator_start(); kor(8); printf("    varmvila: batteriström efter 8 s = %.1f A (motor %.1f A), läge %d\n", batt(), cmd_brake, m_lage); if(m_lage!=GEN_LADDAR||fabsf(batt())>0.05f) fel++;
  kor(m_varm_vila_min*60); printf("    efter varmvila %.0f min: batteriström = %.1f A\n", m_varm_vila_min, batt()); if(m_lage!=GEN_LADDAR||fabsf(batt()-m_varm_a)>0.05f) fel++;
  kor(m_varm_min*60+70); printf("    batteriström efter %.0f min = %.1f A (motor %.1f A)\n", m_varm_vila_min+m_varm_min+1.2f, batt(), cmd_brake); if(fabsf(batt()-m_ladd_a)>0.05f) fel++;
  generator_stopp(); kor(6); m_varm_min=0; m_varm_vila_min=0; nollstall(); generator_start(); kor(22); printf("    varmtid 0 (sommar): batteriström efter 22 s = %.1f A\n", batt()); if(fabsf(batt()-m_ladd_a)>0.05f) fel++;
  m_ladd_a=60; kor(5); /* 31.2: från 30 A tar rampen (2 A/s) längre tid upp till taket än från 35 A */ printf("    ladd 60: motor %.1f A (tak laddmax %.0f)\n", cmd_brake, m_laddmax_a); if(fabsf(cmd_brake-m_laddmax_a)>0.05f) fel++; m_ladd_a=ladd_std; generator_stopp(); kor(6); m_varm_min=5; m_varm_vila_min=5;
  printf("TEST 9b: hoppa över uppvärmningen (sommar) och fasen i statuspaketet\n"); nollstall(); generator_start(); kor(8);
  { unsigned char b[64]; int n=generator_status_paket(b,1); printf("    paket %d byte, fas %d, kvar %d s\n", n, b[15], (b[16]<<8)|b[17]); if(n!=20||b[15]!=1||((b[16]<<8)|b[17])<200) fel++; }
  generator_hoppa_uppvarmning(); kor(1); printf("    1 s efter hoppa: batteriström = %.1f A (rampar 2 A/s, inget hopp)\n", batt()); if(batt()>2.0f*1.0f+0.3f) fel++;
  kor(18); printf("    19 s efter hoppa: batteriström = %.1f A\n", batt()); if(fabsf(batt()-m_ladd_a)>0.05f) fel++;
  { unsigned char b[64]; generator_status_paket(b,1); if(b[15]!=0) fel++; }
  generator_stopp(); kor(6); generator_start(); kor(8); printf("    ny start: batteriström = %.1f A (uppvärmning igen)\n", batt()); if(fabsf(batt())>0.05f) fel++; generator_stopp(); kor(6);
  printf("TEST 10: överspänning (batteriet bortkopplat) släpper bromsen direkt\n"); nollstall(); m_varm_min=0; m_varm_vila_min=0; generator_start(); kor(8);
  for(int i=0;i<20;i++){ st.v_in+=0.4f; kor(0.04f); } rapport("59 V"); if(m_fel!=GEN_FEL_OVERSPANNING||cmd_brake!=0) fel++; st.v_in=51; generator_stopp(); kor(1);
  printf("TEST 11: spänningshopp 50 -> 53 V utan att någon last försvann släpper bromsen (31.8: efter 0,2 s)\n"); nollstall(); st.v_in=50; generator_start(); kor(8); st.v_in=53; kor(0.04f); if(m_fel==GEN_FEL_OVERSPANNING) fel++; /* 31.8: väntar på lasten */ kor(0.26f); rapport("hopp (efter 0,3 s)"); if(m_fel!=GEN_FEL_OVERSPANNING||cmd_brake!=0) fel++; st.v_in=51; generator_stopp(); kor(1);
  printf("TEST 12: nedtrappning nära fullt (0,3 V under full)\n"); nollstall(); generator_start(); kor(25); while(st.v_in<m_full_v-0.35f){ st.v_in+=0.1f; kor(0.2f); } kor(6);
  float vant=m_ladd_a*(m_full_v-st.v_in)/m_trappa_v; printf("    batteriström vid %.1f V = %.1f A (väntat %.1f)\n", st.v_in, batt(), vant); if(fabsf(batt()-vant)>0.3f||m_lage!=GEN_LADDAR) fel++;
  st.v_in=51; generator_stopp(); kor(6); m_varm_min=5; m_varm_vila_min=5;
  printf("TEST 12b (31.6): kall Honda utan choke tänder först efter 4,5 s vevning: första försöket vevar vevtid1 6 s\n"); nollstall(); m_varm_min=0; m_varm_vila_min=0; tand_krav=4.5f;
  generator_start(); kor(9); rapport("kall, efter 9 s"); printf("    försök %d\n", m_forsok_nr); if(m_lage!=GEN_LADDAR||!gar||m_forsok_nr!=1) fel++;
  generator_stopp(); kor(6);
  { float v1=m_vev_tid1_s; m_vev_tid1_s=m_vev_tid_s; nollstall(); tand_krav=4.5f; generator_start(); kor(25); rapport("samma kalla Honda med 3 s första vevning (som 31.5)"); if(m_fel!=GEN_FEL_STARTADE_INTE) fel++; generator_stopp(); kor(1); m_vev_tid1_s=v1; }
  m_varm_min=5; m_varm_vila_min=5;
  printf("TEST 13: förluster 13 %% utan STATUS 4: batteriströmmen blir ändå inställd (30 A)\n"); nollstall(); m_varm_min=0; m_varm_vila_min=0; sim_verk=0.87f; sim_status4=false;
  generator_start(); kor(25); printf("    ladd %.0f A: batteri %.1f A (motor %.1f A, utan verk hade det blivit %.1f A)\n", m_ladd_a, batt(), cmd_brake, m_ladd_a*sim_verk);
  if(m_lage!=GEN_LADDAR||fabsf(batt()-m_ladd_a)>0.3f||ladd_std!=30.0f) fel++;
  for(int k=10;k<=30;k+=10){ m_ladd_a=k; kor(8); printf("    ladd %d A: batteri %.1f A\n", k, batt()); if(fabsf(batt()-k)>0.3f) fel++; } m_ladd_a=ladd_std; generator_stopp(); kor(6);
  printf("TEST 14: verkliga förluster 20 %% (verk 0,87 fel), STATUS 4 hörs: rättas mot uppmätt ström\n"); nollstall(); m_varm_min=0; m_varm_vila_min=0; sim_verk=0.80f; sim_status4=true; m_ladd_a=30;
  generator_start(); kor(5); printf("    efter 5 s: batteri %.1f A, rättning %+.1f A\n", batt(), m_ladd_korr_a);
  kor(30); printf("    efter 35 s: batteri %.1f A (inställt %.0f), rättning %+.1f A, motor %.1f A\n", batt(), m_ladd_a, m_ladd_korr_a, cmd_brake);
  if(fabsf(batt()-m_ladd_a)>0.5f||cmd_brake>m_laddmax_a) fel++;
  m_ladd_a=60; kor(30); printf("    ladd 60: motor %.1f A (tak laddmax %.0f), rättning %+.1f A (fryst i taket)\n", cmd_brake, m_laddmax_a, m_ladd_korr_a); if(fabsf(cmd_brake-m_laddmax_a)>0.05f||m_ladd_korr_a>GEN_KORR_MAX_A) fel++;
  m_ladd_a=ladd_std; generator_stopp(); kor(6);
  printf("TEST 14b: galen STATUS 4 (visar 0 A): rättningen stannar vid +%.0f A\n", GEN_KORR_MAX_A); nollstall(); m_varm_min=0; m_varm_vila_min=0; sim_verk=0.87f; sim_status4=true; m_ladd_a=25;
  generator_start(); kor(6); sim_status4=false; st.current_in=0; for(int i=0;i<250;i++){ st.rx_time_4=sim_now; kor(0.2f); }
  printf("    batteri %.1f A, rättning %+.1f A, motor %.1f A\n", batt(), m_ladd_korr_a, cmd_brake); if(m_ladd_korr_a>GEN_KORR_MAX_A+0.01f||batt()>m_ladd_a+GEN_KORR_MAX_A+0.3f) fel++;
  st.rx_time_4=0; m_ladd_a=ladd_std; generator_stopp(); kor(6); sim_verk=0.87f; m_varm_min=5; m_varm_vila_min=5;
  printf("TEST 15: gen start medan Car_Client skickar nödstopp var 200:e ms: ett meddelande per försök\n"); nollstall(); sim_antal_vagras=0;
  for(int i=0;i<15;i++){ generator_nodstopp(); if(i==5) generator_start(); kor(0.2f); }
  rapport("start under upprepat nödstopp"); printf("    meddelanden: %d (väntat 1)\n", sim_antal_vagras); if(sim_antal_vagras!=1||m_lage!=GEN_AV||kill_open) fel++;
  sim_now+=2000*SIM_TICK_PER_MS; sim_antal_vagras=0; generator_start(); generator_nodstopp(); kor(0.2f); for(int i=0;i<5;i++){ generator_nodstopp(); kor(0.2f); }
  rapport("start godtagen, nödstopp innan tråden hann"); printf("    meddelanden: %d (väntat 1)\n", sim_antal_vagras); if(sim_antal_vagras!=1||m_lage!=GEN_AV||kill_open) fel++;
  sim_now+=2000*SIM_TICK_PER_MS; sim_antal_vagras=0; generator_start(); kor(1); rapport("start efter släppt nödstopp"); if(sim_antal_vagras!=0||(m_lage!=GEN_VEVAR&&m_lage!=GEN_KOLLAR)) fel++; generator_stopp(); kor(6);

  // ---------------- 30.32 ----------------
  printf("TEST 16: lång vinterladdning (35 min) med ChibiOS riktiga ST2MS: varmvila 0 A -> 5 A -> 30 A och kvar på 30 A\n");
  nollstall(); m_varm_vila_min=5; m_varm_min=5; generator_start(); kor(3);
  { float t=3; int fas_fel=0; float min_full=99, max_vila=0, min_varm=99, max_varm=0;
    while(t<35*60){ kor(1); t+=1;
      float b=batt(); float tl=t-2.5f; // LADDAR börjar ca 2,5 s efter start
      if(tl>5 && tl<295){ if(b>max_vila) max_vila=b; }
      else if(tl>310 && tl<595){ if(b<min_varm) min_varm=b; if(b>max_varm) max_varm=b; }
      else if(tl>680){ if(b<min_full) min_full=b; }
      if(m_lage!=GEN_LADDAR) fas_fel++; }
    float k=0; int fas=varm_fas(&k);
    printf("    varmvila max %.1f A, varmladdning %.1f-%.1f A, full laddning (11-35 min) min %.1f A, fas nu %d, %d fel läge\n", max_vila, min_varm, max_varm, min_full, fas, fas_fel);
    if(max_vila>0.05f||fabsf(min_varm-m_varm_a)>0.05f||fabsf(max_varm-m_varm_a)>0.05f||fabsf(min_full-m_ladd_a)>0.05f||fas!=0||fas_fel) fel++; }
  generator_stopp(); kor(8);

  printf("TEST 17: batterispänningen (STATUS 5) saknas, är gammal eller orimlig\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; tyst5=true; st.rx_time_5=0; generator_start(); kor(1); rapport("start utan STATUS 5"); if(m_fel!=GEN_FEL_SPANNING||kill_open||m_lage!=GEN_STOPPAD_FEL) fel++;
  generator_stopp(); kor(1); nollstall(); st.v_in=30; generator_start(); kor(1); rapport("start vid 30 V (orimligt)"); if(m_fel!=GEN_FEL_SPANNING||kill_open) fel++;
  generator_stopp(); kor(1); nollstall(); generator_start(); kor(25); if(m_lage!=GEN_LADDAR) fel++;
  tyst5=true; { int i; for(i=0;i<100 && m_lage==GEN_LADDAR;i++) varv(); printf("    STATUS 5 tystnade under laddning: fel efter %.2f s, broms %.1f A\n", i*0.04f, cmd_brake); }
  rapport("STATUS 5 tyst under laddning"); if(m_fel!=GEN_FEL_SPANNING||cmd_brake!=0||kill_open) fel++;
  generator_stopp(); kor(6); nollstall(); generator_start(); kor(25); st.v_in=39; kor(0.04f); rapport("39 V under laddning"); if(m_fel!=GEN_FEL_SPANNING||cmd_brake!=0) fel++;
  generator_stopp(); kor(6); nollstall(); m_start_v=49.5; st.rx_time_5=0; tyst5=true; st.v_in=45; generator_auto(true); kor(35); rapport("auto utan STATUS 5"); if(m_lage!=GEN_AV) fel++; generator_auto(false); m_start_v=0;
  nollstall(); { float v=0; st.rx_time_5=0; tyst5=true; kor(0.1f); if(generator_vin(&v)) { printf("    generator_vin svarar utan STATUS 5\n"); fel++; } }

  printf("TEST 18: fel släpper motorn direkt (övervarv under vevning)\n");
  nollstall(); m_maxvarv=1000; generator_start(); { int i; for(i=0;i<250 && m_lage!=GEN_STOPPAD_FEL;i++) varv(); }
  printf("    fel %s, vevström direkt efter = %.1f A\n", fel_namn(m_fel), cmd_crank); if(m_fel!=GEN_FEL_OVERVARV||cmd_crank!=0) fel++;
  m_maxvarv=4200; generator_stopp(); kor(6);

  printf("TEST 19: Hondan stannar inte (reläet fastbränt)\n");
  nollstall(); rela_fast=true; generator_start(); kor(25); generator_stopp(); kor(5); rapport("5 s efter stopp"); if(m_lage!=GEN_STOPPAR) fel++;
  kor(2); rapport("7 s efter stopp"); if(m_fel!=GEN_FEL_STANNAR_INTE||m_lage!=GEN_STOPPAD_FEL||cmd_brake!=0||cmd_crank!=0) fel++;
  rela_fast=false; generator_stopp(); kor(6);
  nollstall(); rela_fast=true; generator_start(); kor(25); generator_nodstopp(); kor(3); if(m_fel!=GEN_FEL_NODSTOPP) fel++; kor(4); rapport("7 s efter nödstopp (relä fast)"); if(m_fel!=GEN_FEL_STANNAR_INTE) fel++;
  rela_fast=false; generator_stopp(); kor(6);
  nollstall(); generator_start(); kor(25); generator_stopp(); kor(8); rapport("vanligt stopp"); if(m_lage!=GEN_AV||m_fel!=GEN_FEL_INGET) fel++;

  printf("TEST 20: nedtrappning mot batteri med inre resistans 0,065 ohm pendlar inte\n");
  for(int v=0; v<2; v++){ float trappa = v==0 ? 1.0f : 0.6f;
    nollstall(); m_trappa_v=trappa; sim_R=0.065f; sim_ocv=m_full_v-2.1f; generator_start(); kor(40);
    float mn=99, mx=0, vmx=0; for(int i=0;i<500;i++){ varv(); float b=batt(); if(b<mn)mn=b; if(b>mx)mx=b; if(st.v_in>vmx)vmx=st.v_in; }
    printf("    trappa %.1f V, vila %.1f V: batteriström %.1f-%.1f A under 20 s, högst %.2f V, läge %s\n", trappa, sim_ocv, mn, mx, vmx, lage_namn(m_lage));
    if(m_lage!=GEN_LADDAR||mx-mn>1.0f||vmx>m_full_v) fel++;
    // vilospänningen stiger 0,5 V på 50 s (i verkligheten långsammare)
    for(int i=0;i<50;i++){ sim_ocv+=0.01f; kor(1); } mn=99; mx=0; for(int i=0;i<500;i++){ varv(); float b=batt(); if(b<mn)mn=b; if(b>mx)mx=b; }
    printf("      vila %.1f V: batteriström %.1f-%.1f A, läge %s\n", sim_ocv, mn, mx, lage_namn(m_lage)); if(m_lage!=GEN_LADDAR||mx-mn>1.0f) fel++;
    generator_stopp(); kor(6); }
  m_trappa_v=trappa_std;

  printf("TEST 21: hoppa över uppvärmningen mot batteri med inre resistans: rampar, inget falskt överspänningsfel\n");
  nollstall(); m_varm_vila_min=5; m_varm_min=5; sim_R=0.065f; sim_ocv=50.0f; generator_start(); kor(320); printf("    varmladdning: %.1f A\n", batt());
  generator_hoppa_uppvarmning(); { float forra=batt(), steg=0; for(int i=0;i<500;i++){ varv(); float b=batt(); if(b-forra>steg) steg=b-forra; forra=b; }
    kor(10); printf("    sedan: %.1f A, största ökning per varv %.3f A (2 A/s = 0,04), fel %s\n", batt(), steg, fel_namn(m_fel)); if(steg>0.05f||m_fel!=GEN_FEL_INGET||fabsf(batt()-m_ladd_a)>0.3f) fel++; }
  generator_stopp(); kor(6);

  printf("TEST 22: terminalen vägrar farliga kombinationer\n");
  nollstall(); steg_kvar=1000000; sim_tyst=true;
  { const char *a1[]={"gen","maxspanning","0"}; terminal_gen(3,a1); if(m_maxspanning_v!=55.0f) fel++;
    const char *a2[]={"gen","full","56"}; terminal_gen(3,a2); if(m_full_v!=full_std) fel++;
    const char *a3[]={"gen","startspanning","54.5"};	/* över full (54,2 sedan 31.3) */ terminal_gen(3,a3); if(m_start_v!=0.0f) fel++;
    const char *a4[]={"gen","maxspanning","53"}; terminal_gen(3,a4); if(m_maxspanning_v!=55.0f) fel++;
    const char *a5[]={"gen","full","53"}; terminal_gen(3,a5); if(m_full_v!=53.0f) fel++;
    const char *a6[]={"gen","startspanning","50"}; terminal_gen(3,a6); if(m_start_v!=50.0f) fel++;
    printf("    maxspanning %.1f, full %.1f, startspanning %.1f (väntat 55,0 / 53,0 / 50,0)\n", m_maxspanning_v, m_full_v, m_start_v);
    m_full_v=full_std; m_start_v=0; sim_tyst=false; }

  printf("TEST 23: timers efter mer än 429,5 s (ST2MS-överslaget)\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; generator_nodstopp(); kor(0.1f); sim_now+=4294968; sim_antal_vagras=0; generator_start(); kor(1);
  rapport("start 429,5 s efter nödstopp"); if(sim_antal_vagras!=0||m_lage==GEN_AV) fel++; generator_stopp(); kor(6);
  nollstall(); m_tapp_s=600; generator_start(); kor(25); sim_timeout=true; kor(590); if(m_lage!=GEN_LADDAR) fel++; generator_stopp(); kor(6); nollstall(); m_tapp_s=600; generator_start(); kor(25); sim_timeout=true; kor(615); rapport("tapp 600 s (en körning)"); if(m_fel!=GEN_FEL_INGEN_KONTAKT||gar) fel++;
  m_tapp_s=120; sim_timeout=false; generator_stopp(); kor(1);

  // ---------------- 31.7 ----------------
  printf("TEST 24 (31.7): laddmålet 75 %%: start vid vila 51,0 V (ca 19 %%), STATUS 4 hörs, stannar vid 75 %%\n");
  if(m_mal_pct!=75.0f||m_kap_ah!=80.0f){ printf("    FEL grundvärden mal %.0f kapacitet %.0f\n", m_mal_pct, m_kap_ah); fel++; }
  nollstall(); m_varm_vila_min=0; m_varm_min=0; sim_status4=true; sim_verk=0.87f; st.v_in=51.0f; kor(2);
  generator_start(); kor(1); { int s=1; while(m_lage!=GEN_AV && s<3*3600){ kor(10); s+=10; }
    printf("    stannade efter %.0f min: läge %s, laddat %.1f Ah, uppskattat %.1f %% (start %.1f %%)\n", s/60.0, lage_namn(m_lage), m_laddat_ah, uppskattad_pct(), m_start_pct);
    float vant_ah=(75.0f-soc_ur_spanning(51.0f))*0.8f;
    if(m_lage!=GEN_AV||m_fel!=GEN_FEL_INGET||fabsf(m_laddat_ah-vant_ah)>0.3f||s<80*60||s>100*60) fel++; }
  { unsigned char b[64]; int n=generator_status_paket(b,1); printf("    statuspaket: %d byte, uppskattat %d %%, mål %d %%\n", n, b[18], b[19]); if(n!=20||b[18]!=75||b[19]!=75) fel++; }

  printf("TEST 24b: utan STATUS 4 räknas laddningen ur motorströmmen (|A|·duty·verk)\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; sim_status4=false; st.rx_time_4=0; m_batt_ok=false; st.v_in=52.0f; kor(2);
  generator_start(); kor(1); { int s=1; while(m_lage!=GEN_AV && s<3*3600){ kor(10); s+=10; }
    float vant_ah=(75.0f-soc_ur_spanning(52.0f))*0.8f;
    printf("    start %.0f %%, stannade efter %.0f min, laddat %.1f Ah (väntat %.1f)\n", soc_ur_spanning(52.0f), s/60.0, m_laddat_ah, vant_ah);
    if(m_lage!=GEN_AV||fabsf(m_laddat_ah-vant_ah)>0.3f) fel++; }

  printf("TEST 24c: spänningsdipp vid start (roboten körde): procenten tas ur högsta spänningen senaste minuten\n");
  nollstall(); st.v_in=52.0f; kor(40); st.v_in=49.0f; kor(10); generator_start(); kor(1);
  printf("    vila 52,0 V, nu 49,0 V: start %.1f %% (52,0 V = %.1f %%, 49,0 V = %.1f %%)\n", m_start_pct, soc_ur_spanning(52.0f), soc_ur_spanning(49.0f));
  if(fabsf(m_start_pct-soc_ur_spanning(52.0f))>0.1f) fel++; generator_stopp(); kor(6);
  nollstall(); st.v_in=52.0f; kor(40); st.v_in=49.0f; kor(65); generator_start(); kor(1);
  printf("    efter 65 s på 49,0 V: start %.1f %%\n", m_start_pct); if(fabsf(m_start_pct-soc_ur_spanning(49.0f))>0.1f) fel++; generator_stopp(); kor(6);

  printf("TEST 24d: start över målet vägras (vila 53,0 V), gen mal 0 laddar ändå, automatiken startar inte heller\n");
  nollstall(); st.v_in=53.0f; kor(2); generator_start(); kor(2); rapport("start vid 53,0 V"); if(m_lage!=GEN_AV||kill_open) fel++;
  m_mal_pct=0; generator_start(); kor(2); rapport("gen mal 0"); if(m_lage==GEN_AV) fel++; generator_stopp(); kor(6); m_mal_pct=75;
  nollstall(); m_start_v=53.5f; st.v_in=53.0f; generator_auto(true); kor(35); rapport("auto vid 53,0 V, startspanning 53,5"); if(m_lage!=GEN_AV||kill_open) fel++; generator_auto(false); m_start_v=49.5f;

  printf("TEST 24e: spänningen `full` stoppar fortfarande före målet (reserv)\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; st.v_in=50.0f; kor(2); generator_start(); kor(25); while(st.v_in<54.3f){ st.v_in+=0.1f; kor(0.2f); } kor(8);
  rapport("54,3 V"); if(m_lage!=GEN_AV||m_fel!=GEN_FEL_INGET) fel++; st.v_in=51;

  printf("TEST 24f: terminalen: gen mal 10 och 80 vägras (31.8: högst 75), 70 och 0 går\n");
  nollstall(); steg_kvar=1000000; sim_tyst=true;
  { const char *a1[]={"gen","mal","10"}; terminal_gen(3,a1); if(m_mal_pct!=75.0f) fel++;
    const char *a2[]={"gen","mal","70"}; terminal_gen(3,a2); if(m_mal_pct!=70.0f) fel++;
    const char *a4[]={"gen","mal","80"}; terminal_gen(3,a4); if(m_mal_pct!=70.0f) fel++;   /* 31.8: högst 75 % */
    const char *a3[]={"gen","mal","0"}; terminal_gen(3,a3); if(m_mal_pct!=0.0f) fel++;
    printf("    mal efter 10/70/80/0: %.0f\n", m_mal_pct); m_mal_pct=75; sim_tyst=false; }
  sim_status4=false;

  // ---------------- 31.7 ----------------
  printf("TEST 25 (31.7): automatiken startar medan roboten kör (40 A, batteriet egentligen 52,0 V = 40 %%)\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; sim_status4=true; sim_R=0.065f; sim_ocv=52.0f; sim_driv=true; sim_driv_a=40.0f; m_start_v=49.5f;
  kor(2); printf("    spänning under körning %.2f V (vila %.1f V)\n", st.v_in, sim_ocv); generator_auto(true); kor(40);
  printf("    start: %.1f %% (rätt %.1f %%, utan kompensering hade det blivit %.1f %%), läge %s\n", m_start_pct, soc_ur_spanning(52.0f), soc_ur_spanning(st.v_in), lage_namn(m_lage));
  if(m_lage!=GEN_LADDAR||fabsf(m_start_pct-soc_ur_spanning(52.0f))>1.0f) fel++;
  kor(600); printf("    10 min laddning medan den kör 40 A: netto %.1f Ah, uppskattat %.1f %%, läge %s\n", m_laddat_ah, uppskattad_pct(), lage_namn(m_lage));
  if(m_laddat_ah>-1.0f||m_lage!=GEN_LADDAR) fel++;   /* 30 A in, 40 A ut: batteriet tappar */
  for(int i=0;i<40;i++){ sim_driv_a-=1.0f; kor(0.1f); } /* gasrampen: 40 -> 0 A på 4 s */ if(m_lage!=GEN_LADDAR) fel++;
  { float u0=uppskattad_pct(); int s=0; while(m_lage==GEN_LADDAR && s<3*3600){ kor(10); s+=10; }
    printf("    roboten stannar: elverket stoppar efter %.0f min till, uppskattat %.1f %%, läge %s\n", s/60.0, uppskattad_pct(), lage_namn(m_lage));
    float vant_min=(75.0f-u0)*0.8f/30.0f*60.0f; (void)vant_min; if(m_lage!=GEN_AV||m_fel!=GEN_FEL_INGET||fabsf(uppskattad_pct()-75.0f)>0.5f) fel++; }
  generator_auto(false); m_start_v=49.5f; kor(8);

  printf("TEST 25b: samma men drivnings-VESC:en skickar STATUS 4 (batteriström direkt)\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; sim_status4=true; sim_R=0.065f; sim_ocv=52.0f; sim_driv=true; sim_driv_status4=true; sim_driv_a=40.0f;
  kor(2); generator_start(); kor(2); printf("    start %.1f %%\n", m_start_pct); if(fabsf(m_start_pct-soc_ur_spanning(52.0f))>1.0f) fel++;
  kor(60); printf("    netto efter 1 min: %.2f Ah (väntat ca -0,17)\n", m_laddat_ah); if(m_laddat_ah>0.0f) fel++; generator_stopp(); kor(8);

  printf("TEST 25c: gen inre 0 stänger av kompenseringen\n");
  nollstall(); m_inre_r=0; sim_R=0.065f; sim_ocv=52.0f; sim_driv=true; sim_driv_a=40.0f; kor(65); generator_start(); kor(2);
  printf("    start %.1f %% (okompenserat %.1f %%)\n", m_start_pct, soc_ur_spanning(52.0f-2.6f)); if(fabsf(m_start_pct-soc_ur_spanning(52.0f-2.6f))>1.0f) fel++;
  generator_stopp(); kor(8); m_inre_r=0.065f; sim_status4=false;

  /* 31.8: överspänningsskyddet och last som försvinner */
  { struct { const char *namn; float lagg_ms; float steg_a; int ska_losa; } f[] = {
      {"26a: laddar 30 A, kör 40 A, spaken släpps tvärt (40 -> 0 A i ett varv)", 0, 40, 0},
      {"26b: samma, drivningens CAN-status släpar 100 ms", 100, 40, 0},
      {"26c: samma, 60 A tvärt (hopp 3,9 V)", 0, 60, 0},
      {"26d: drivningens status släpar 400 ms (mer än väntan 200 ms): löser ut som förut", 400, 40, 1} };
    for(unsigned k=0;k<sizeof f/sizeof f[0];k++){
      printf("TEST %s\n", f[k].namn);
      nollstall(); m_varm_vila_min=0; m_varm_min=0; m_mal_pct=0; sim_status4=true; sim_R=0.065f; sim_ocv=51.0f; sim_driv=true; sim_driv_a=f[k].steg_a; sim_driv_lagg_ms=f[k].lagg_ms;
      generator_start(); kor(30); float v0=st.v_in; if(m_lage!=GEN_LADDAR){ printf("    laddar inte (%s)\n", lage_namn(m_lage)); fel++; continue; }
      sim_driv_a=0; varv(); float v1=st.v_in; kor(1);
      printf("    spänning %.2f -> %.2f V, läge %s fel %s\n", v0, v1, lage_namn(m_lage), fel_namn(m_fel));
      int lost = m_fel==GEN_FEL_OVERSPANNING; if(lost!=f[k].ska_losa) fel++;
      generator_stopp(); kor(8); m_mal_pct=75; } }
  printf("TEST 26e: batteriet kopplas bort under laddning (+2,5 V utan att någon ström försvinner): löser ut inom 0,3 s\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; m_mal_pct=0; sim_status4=true; sim_R=0.065f; sim_ocv=51.0f; sim_driv=true; sim_driv_a=20.0f;
  generator_start(); kor(30); sim_v_extra=2.5f; { int n=0; while(m_fel!=GEN_FEL_OVERSPANNING && n<50){ varv(); n++; }
    printf("    löste ut efter %d varv (%d ms), läge %s\n", n, n*40, lage_namn(m_lage)); if(m_fel!=GEN_FEL_OVERSPANNING||n*40>300) fel++; }
  printf("TEST 26f: spänningen över maxspanning 55 V: löser ut direkt, även om lasten försvinner samtidigt\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; m_mal_pct=0; sim_status4=true; sim_R=0.065f; sim_ocv=51.0f; sim_driv=true; sim_driv_a=40.0f;
  generator_start(); kor(30); sim_v_extra=4.0f; sim_driv_a=0; varv(); printf("    v %.1f V, fel %s\n", st.v_in, fel_namn(m_fel)); if(m_fel!=GEN_FEL_OVERSPANNING) fel++;
  printf("TEST 26g (31.9): 40 A släpps och den lägre strömmen hörs FÖRE spänningen (STATUS 5 senare): inget fel upp till 200 ms\n");
  { const int v[]={0,1,2,3,9}; for(int i=0;i<5;i++){ int t=hopp_prov(v[i],0,100,-1); printf("    strömmen hörd %d varv före: %s\n", v[i], fel_namn(m_fel)); if(t!=-1||m_lage!=GEN_LADDAR) fel++; }
    int t=hopp_prov(10,0,100,-1); printf("    strömmen hörd 10 varv före (utanför 200 ms): %s\n", fel_namn(m_fel)); if(t<0||m_fel!=GEN_FEL_OVERSPANNING) fel++; }
  printf("TEST 26h (31.9): batteriet bort (+2,5 V) strax efter att 40 A släppts: löser ut inom 0,3 s oavsett eftersläpning\n");
  { int varst=0, missar=0, n=0; for(int vl=0;vl<=5;vl++) for(int il=0;il<=100;il+=20) for(int d=0;d<=400;d+=20){ int t=hopp_prov(vl,il,100,100+d); n++; if(t<0) missar++; else if(t-vl*20>varst) varst=t-vl*20; }
    printf("    %d fall, %d utan utlösning, längst %d ms efter att spänningen hördes\n", n, missar, varst); if(missar||varst>300) fel++; }
  m_mal_pct=75; sim_status4=false;

  // ---------------- 31.9: Pi-vakten ----------------
  #define PI(sek,livs) do{ pi_livs=(livs); pi_n=0; sim_plan=pi_plan; kor(sek); sim_plan=0; }while(0)
  printf("TEST 27a (31.9): Pi:n dör under obemannad automatladdning: stopp efter 5 s, ingen omstart\n");
  nollstall(); m_varm_vila_min=0; m_varm_min=0; m_start_v=49.5f; st.v_in=48; m_mal_pct=0; generator_auto(true); PI(45,true); rapport("automatik, Car_Client utan klient"); if(m_lage!=GEN_LADDAR) fel++;
  kor(3.9f); if(m_lage!=GEN_LADDAR) { printf("    stoppade för tidigt\n"); fel++; } kor(0.4f); if(m_lage!=GEN_STOPPAR||kill_open||cmd_brake!=0) fel++; rapport("5,3 s tyst"); kor(8); rapport("Hondan stannad"); if(m_lage!=GEN_STOPPAD_FEL||m_fel!=GEN_FEL_PI_BORTA||gar) fel++;
  kor(120); if(m_lage!=GEN_STOPPAD_FEL) fel++; PI(60,true); rapport("Pi:n tillbaka i 60 s (felet kvar, ingen egen omstart)"); if(m_lage!=GEN_STOPPAD_FEL||m_fel!=GEN_FEL_PI_BORTA) fel++;
  generator_start(); PI(8,true); if(m_lage!=GEN_LADDAR) fel++; rapport("föraren startar igen"); generator_stopp(); kor(3);
  printf("TEST 27b: automatiken startar inte medan Pi:n är borta\n"); nollstall(); m_start_v=49.5f; generator_auto(true); PI(3,true); kor(6); st.v_in=48; kor(60); rapport("48 V, Pi:n borta"); if(m_lage!=GEN_AV||m_fel!=GEN_FEL_INGET) fel++;
  PI(35,true); rapport("Pi:n tillbaka"); if(m_lage==GEN_AV) fel++; generator_stopp(); kor(3);
  printf("TEST 27c: friskt i 10 min utan klient, och en omstart av Car_Client på 4 s: inget stopp\n"); nollstall(); m_start_v=0; generator_start(); PI(600,true); kor(3); PI(60,true); if(m_lage!=GEN_LADDAR) fel++; rapport("10 min + omstart"); generator_stopp(); kor(6);
  printf("TEST 27d: äldre Car_Client (ingen livssignal): tyst utan klient stoppar inte\n"); nollstall(); generator_start(); PI(10,false); kor(120); rapport("2 min tyst"); if(m_lage!=GEN_LADDAR) fel++; generator_stopp(); kor(6);
  printf("TEST 27e: byte till ett program utan livssignal (>5 s): vakten av tills livssignalen hörs igen\n"); nollstall(); generator_start(); PI(3,true); generator_stopp(); kor(10); generator_pi_hord(false); generator_start(); kor(30); if(m_lage!=GEN_LADDAR) fel++;
  generator_pi_hord(true); kor(6); rapport("livssignal och sedan tyst"); if(m_fel!=GEN_FEL_PI_BORTA) fel++; generator_stopp(); kor(6);
  printf("TEST 27f: maskin UTAN elverk (Maxim+ finns inte): Pi:n borta och tillbaka rör inte körningen\n"); nollstall(); can_tyst=true; st.rx_time=0; m_lage=GEN_AV; int ut=0; cmd_tid=sim_now; { const systime_t f=cmd_tid;
    PI(20,true); kor(60); PI(20,true); if(cmd_tid!=f) ut++; }
  printf("    läge %s, fel %s, drivfaktor %.2f, strömkommandon %d\n", lage_namn(m_lage), fel_namn(m_fel), generator_effekt_faktor(), ut); if(m_lage!=GEN_AV||m_fel!=GEN_FEL_INGET||generator_effekt_faktor()!=1.0f||ut) fel++;
  generator_start(); kor(1); PI(5,true); kor(20); printf("    start av misstag: fel %s, drivfaktor %.2f\n", fel_namn(m_fel), generator_effekt_faktor()); if(m_fel!=GEN_FEL_CAN||generator_effekt_faktor()!=1.0f) fel++;
  m_mal_pct=75;

  printf("\n%s (%d fel)\n", fel?"MISSLYCKADES":"ALLA TESTER OK", fel); return fel;
}
