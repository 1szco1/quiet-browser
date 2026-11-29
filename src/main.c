/*
 * Quiet - a small, quiet browser for Linux (GTK4 + WebKitGTK 6).
 * Fork of "Search" by Office Commun (MIT). See NOTICE.md and LICENSE.
 *
 * Tabs down the left, one address field, local TSV data, verified host
 * blocking, user scripts and the portable shortcut set. No extensions,
 * no telemetry.
 */
#include <gtk/gtk.h>
#include <webkit/webkit.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <glib/gstdio.h>

#define FILTER_BASE "https://raw.githubusercontent.com/1szco1/quiet-browser/main/filters/"
#define MANIFEST_URL FILTER_BASE "manifest.json"
#define FILTERS_URL FILTER_BASE "filters.txt"
#define MAX_FILTER_BYTES (1024 * 1024)

typedef struct App App;

typedef struct {
  char *search;
  char *home;
  char *theme;
  char *accent;
  char *sidebar;
  int sidebar_width, corners;
  gboolean block, httpsfirst, crosssite, restore, updatefilters, intro_done, compact;
} Settings;

typedef struct {
  App *app;
  int id;
  GtkWidget *row, *label, *paned;
  WebKitWebView *web, *side;
  char *stack_name;
  char *failed; /* last http:// fallback, to avoid retry loops */
} Tab;

struct App {
  GtkApplication *gapp;
  GtkWidget *window, *entry, *list, *stack, *status;
  GtkWidget *paned, *tab_scroll;
  GtkWidget *find_box, *find_entry;
  GPtrArray *tabs;
  GPtrArray *mru; /* tabs, most recently used first */
  GHashTable *bangs; /* trigger -> URL template with {q} */
  Tab *current;
  GPtrArray *closed; /* closed tab URIs, last = most recent */
  Settings settings;
  char *dir, *filter_sha;
  WebKitUserContentFilter *filter;
  WebKitUserScript *script;
  GtkCssProvider *css;
  gboolean split, active_side, download_wired, fetching;
  int next_id;
};

/* Offline fallback: shipped filters.txt snapshot, plain hostnames only. */
static const char *FALLBACK_HOSTS =
  "click.transactional.agoda.com\nwattpad.com\nemail-analytics.meetup.com\nmyanimelist.net\nrd.remove.bg\nmg.mail.notion.so\nlink.nzz.ch\nvoz.vn\n"
  "delighted.com\nsnl.patch.com\nlink.patch.com\npianoencyclopedia.com\ntlr.stripocdn.email\navforums.com\nsahibinden.com\nr.mail.wowvegas.com\n"
  "hubspotlinks.com\nhubspotlinksstarter.com\nhubspotemail.net\ncineplex.de\ncloudns.net\nwashingtonpost.com\nondemandmsg.sbs.com.au\nbuyandship.com.sg\n"
  "convertkit-mail.com\ntopuniversities.com\nmail.adobe.com\ndropbox.com\ngoogle.com\ntwoo.com\ncommunications.yahoo.com\ncomms.yahoo.net\n"
  "tes.com\nmail.odysee.com\ndigital-eliteboard.com\nfranzis.de\nyoutube.com\nhelpscout.net\nsparkpostmail2.com\ninoreader.com\n"
  "softorbits.com\nhippovideo.co\nstatic.adsugar.ch\necmweb.com\nnewsletter.adnz.co\nmaillist-manage.net\nk-trk.com\nnetline.com\n"
  "tracker.bannerflow.com\nrs6.net\nt.en25.com\nmail.beehiiv.com\nemltrk.com\nbloomreach.co\ncmail19.com\nmail.lbry.com\n"
  "co.in\namazonaws.com\nbeacon.min.js\neloqua.js\nfile-downloads.outbound-links.js\ngatracking.js\nhash.outbound-links.js\noutbound-links.file-downloads.js\n"
  "outbound-links.tagged-events.js\npageview-props.js\npageview-props.tagged-events.js\nrevenue.tagged-events.js\nskimlinks.js\ntagged-events.outbound-links.js\ntagged-events.revenue.js\nv4.analytics\n"
  "acemlna.com\nacemlnb.com\nalcmpn.com\nanimatebookstore.com\naozorabank.co.jp\napp.returnpath.net\naveda.com\nawstrack.me\n"
  "backblaze.com\nbackcountry.com\nbahn.de\nbenchurl.com\nbhphotovideo.com\nbirdsend.net\nbluekai.com\nbmetrack.com\n"
  "bosch-homecomfort.com\ncmail20.com\ncrsend.com\nct.sendgrid.net\ncuenote.jp\ndelivery-status.com\ndemdex.net\ndoctolib.de\n"
  "doubleclick.net\nduolingo.com\nefeedbacktrk.com\nelaine-asp.de\nemlfiles4.com\nepicgames.com\neurowings.com\neventim.de\n"
  "everestengagement.com\neviq.org.au\nexponea.com\nfacebook.com\nfiverr.com\nflipboard.com\ngetblueshift.com\ngetsendmail.com\n"
  "goodwell18.com\ngoogle-analytics.com\ngruene.de\nhilton.com\nhootsuite.com\nimgur.com\ninfo.kansaimiraibank.co.jp\ninformz.net\n"
  "innologica.com\nintercom-mail.com\ninxmail-commerce.com\ninxserver.com\nkeap-link003.com\nkeap-link004.com\nkeap-link005.com\nkeap-link006.com\n"
  "keap-link007.com\nkeap-link008.com\nkeap-link009.com\nkeap-link010.com\nkeap-link011.com\nkeap-link012.com\nkeap-link013.com\nkeap-link014.com\n"
  "keap-link015.com\nkeap-link016.com\nkijiji.ca\nklclick.com\nklclick1.com\nlassuranceretraite.fr\nlist-manage.com\nmailbutler.io\n"
  "mailgun.patreon.com\nmaillist-manage.com\nmembers.babbel.com\nmgmailer.binance.com\nmicrosoft.com\nmightyape.co.nz\nmjt.lu\nmkt2684.com\n"
  "mkt51.net\nmozilla.org\nna1.hs-sales-engage.com\nna1.hubspotlinks.com\nne16.com\nnetcologne.de\nnordvpn.com\noculus.com\n"
  "online.costco.com\npersonaclick.com\npledgebox.com\npstmrk.it\npublish0x.com\nqualtrics.com\nquora.com\nrecolution.de\n"
  "redsift.com\nrevolut.com\ns-pt.jp\nsamsung.net\nsecureserver.net\nsendcloud.net\nsendemail.gate.io\nsendibm1.com\n"
  "sendibt2.com\nsendibt3.com\nsimplicitycrm.com\nsmartrmail.co\nsmtp.net\nsouthwest.com\nsp1-brevo.net\nsparkpostmail.com\n"
  "sparkpostmail1.com\nspmailtechnol.com\nspmailtechnolo.com\nspreadshirt.net\nstarbucks.com\nsubstack.com\nsubstackcdn.com\ntelekom-dienste.de\n"
  "theatlantic.com\ntitus.de\ntourlane.com\ntradewhy.cn\ntravelperk.com\ntravis-ci.com\ntripadvisor.com\nuseinsider.com\n"
  "vzbv.de\nwarehousefashion.com\nwebex.com\nwix.com\nzalando.com\nzippingcare.com\nimg.promio-connect.com\nomni.soundestlink.com\n"
  "1.1.1.l80.js\nn.2.1.js\nn.2.1.l50.js\nn.2.1.l60.js\n00px.net\n03d1265eb7.com\n094kk.com\n0c5351790d.com\n"
  "0cf.io\n123apps.com\n143flix.com\n163.com\n1pdata.app\n1rx.io\n2020mustang.com\n21wiz.com\n"
  "247-inc.net\n24smi.net\n255md.com\n2cnt.net\n2gis.ru\n2mdn.net\n2o7.net\n2trk.info\n"
  "2xclick.ru\n2xclock.com\n3-q.cc\n3354797.com\n33across.com\n360.cn\n360yield.com\n3ebra.net\n"
  "3gl.net\n3lift.com\n3pkf5m0gd.com\n451.io\n484930494.com\n4dex.io\n4dsply.com\n4strokemedia.com\n"
  "50bangzh.com\n51.la\n53kf.com\n58.com\n58.com.cn\n58cdn.com.cn\n5949390294.com\n6025be1756.com\n"
  "60ah.com\n6opo.com\n6sc.co\n6sense.com\n7ad.org\n7db8cf0dcd.com\n7eer.net\n7gra.us\n"
  "7kprtners.com\n7seasky.com\n91app.io\na-mo.net\na-mx.com\na28bedd7c2.com\na3kvau184uea.com\na594065edc.com\n"
  "a8.net\nab-ct.ru\nabaadvertisement.com\nabacusemedia.com\nabcsinsights.com\nabr.ge\nabtasty.com\nabtshield.com\n"
  "abv.bg\naccdab.net\naccesstrade.net\nacclaimedbread.com\nacecounter.com\naceplanet.co.kr\nacint.net\nacq.io\n"
  "acrosspf.com\nacstat.com\naction-mcfr.ru\nactonsoftware.com\nacuityplatform.com\nacustomizedgift.com\nad-m.asia\nad-plus.com.tr\n"
  "ad-score.com\nad-srv.net\nad-stir.com\nad-tech.ru\nad-track.jp\nad.gt\nad4989.co.kr\nadaether.com\n"
  "adalyser.com\nadangle.online\nadaraanalytics.com\nadbestnet.com\nadbro.me\nadcdnweb.site\nadclickad.com\nadcrew.co\n"
  "addoor.net\nadentifi.com\nadexo.ir\nadfixus.com\nadforge.io\nadform.net\nadfox.ru\nadgebra.co.in\n"
  "adgeek.net\nadgile.media\nadglare.net\nadhese.com\nadhigh.net\nadhouseapi.com\nadiam.tech\nadinc.kr\n"
  "adingo.jp\nadinsight.co.kr\nadipolo.live\nadition.com\naditude.cloud\nadjust.com\nadkernel.com\nadleadevent.com\n"
  "adlightning.com\nadlook.tech\nadlpo.com\nadman.gr\nadmanmedia.com\nadmaru.com\nadmaru.net\nadmaster.cc\n"
  "admatic.com.tr\nadmatic.de\nadmatrix.jp\nadmd.ink\nadmedo.com\nadmicro.vn\nadmixer.co.kr\nadmixer.net\n"
  "admon.pro\nadmost.com\nadnami.io\nadnml.net\nadnpbs.com\nadnuntius.com\nadnuntius.delivery\nadnxs-simple.com\n"
  "adnxs.com\nadnxs.net\nadnxtr.com\nadnz.co\nadobe.com\nadobe.io\nadobecqms.net\nadobedc.net\n"
  "adocean.pl\nadop.cc\nadotmob.com\nadovid.com\nadplay.ru\nadplsr.com\nadpnut.com\nadpool.bet\n"
  "adprime.com\nadprimus.com\nadpushup.com\nadradv.io\nadrecover.com\nadretriever.com\nadriver.ru\nadroll.com\n"
  "adrsbl.io\nadrta.com\nads-bidfuse.com\nads-radiantfusion.co\nads-rtbdemand.com\nads-tinyorbit.com\nadsafeprotected.com\nadsbetnet.com\n"
  "adscale.de\nadsco.re\nadseedtech.com\nadsinteractive.com\nadskeeper.com\nadsmovil.com\nadsninja.ca\nadsok.co\n"
  "adspector.io\nadspector.ru\nadspeed.net\nadspend.space\nadspsp.com\nadsrvr.cn\nadsrvr.org\nadstk.io\n"
  "adswizz.com\nadsxtits.com\nadtarget.biz\nadtarget.com.tr\nadtarget.me\nadtdp.com\nadtec.ru\nadtech.ink\n"
  "adtechmon.com\nadtelligent.com\nadthrive.com\nadtng.com\nadtonos.com\nadtriba.com\nadtscriptshark.com\nadup-tech.com\n"
  "advanced-web-analytics.com\nadvangelists.com\nadvanseads.com\nadventive.com\nadventori.com\nadvertising.com\nadvertserve.com\nadvertune.com\n"
  "advividnetwork.com\nadvmusic.com\nadvolve.io\nadwebcode.gr\nadx.bid\nadx.com.ru\nadxserve.com\nadzerk.net\n"
  "aedi.ai\naf-110.com\naffec.tv\naffiliations.site\naffinity.com\nafilio.com.br\nafp.ai\nafrdtech.com\n"
  "aftervelvet.com\nagency2.ru\nagenteimmobiliare.info\naggle.net\nagilesrv.com\nagilone.com\nagkn.com\nagl002.online\n"
  "agl010.pro\nagrvt.com\nagtcmuohbt.in\nahrefs.com\naidata.io\naidemsrv.com\naifpleasurebeh.org\naihelp.net\n"
  "aimroas.com\naino7.sbs\nairbridge.io\nairshedcoart.com\nairtory.com\naisdr.com\naiservice.vn\naisiteanalytics.com\n"
  "aivideofeed.com\naj1047.online\naj1559.online\naj1907.online\naj1987.online\naj2438.online\naj2532.bid\najscdn.com\n"
  "akfzziowsd.in\naksiamp.com\nakstat.io\nal-adtech.com\nalaphoid.com\nalbacross.com\nalchemer.eu\nalchemyx.tech\n"
  "alfalfaemployeeresource.com\nalfasense.com\nalfasns.com\nalgolia.io\naliapp.org\nalibaba.com\naliexpress.com\naliyun.com\n"
  "alketech.eu\nalkimi-onboarding.com\nallowtohimselfew.org\nallyable.com\nalm.com\nalma-amr.net\nalocdn.com\nalphonso.tv\n"
  "alpixtrack.com\naltergeo.ru\naltitude-arena.com\naltmetric.com\namateur.tv\namazon-adsystem.com\namcdn.vn\namgs5.com\n"
  "amildarrobomb.com\namocrm.ru\namplitude.com\nampscamp.net\namspbs.com\namung.us\namx1.net\namxrtb.com\n"
  "analyt.ir\nanalytics-egain.com\nanalytics-event.com\nanalytics-sm.com\nanalyticssystems.net\nanalyze.ly\nandata.ru\nandbeyond.media\n"
  "andthoughmy.org\nangularpoppyrobbing.com\nanimeapp.org\naniview.com\nannalect.com\nannualunion.com\nanonymised.io\nanura.io\n"
  "anyadx.live\nanyclip.com\nanyrtb.com\naoneroom.com\naotter.net\nap.org\naparat.com\napester.com\n"
  "api-taboola.com\napiarydata.net\naplo-evnt.com\naplu.io\napollo.io\napp-us1.com\napp.link\nappdynamics.com\n"
  "appier.net\napplovin.com\nappocean.media\nappointeeivyspongy.com\nappsci.io\nappsflyer.com\nappsflyersdk.com\napptracer.ru\n"
  "aprtx.com\naralego.com\naralego.net\narcade.software\narchive-digger.com\narnedtolethi.com\naroundcommoditysway.com\narrivalist.com\n"
  "aseasky.link\naserve1.net\naskjdhaa.com\naskmiso.com\naskspot.io\nasmaraku.com\naso1.net\nassertcom.de\n"
  "assetsconfigcdn.org\nastarsbuilding.com\nastonishlandmassnervy.com\nastoopolitet.org\nastronautlividlyreformer.com\nastutebot.com\nat-o.net\natgsvcs.com\n"
  "athena-tech.eu\nati-host.net\natlas-3ib.com\natlassian.com\natlassian.net\natmtd.com\natp.fox\natpnd.com\n"
  "atpodqbap.in\natraffic.ru\natsptp.com\nattentivemobile.com\nattntags.com\natwola.com\naudioeye.com\naudiretrade.fm\n"
  "audrte.com\nauone.jp\naustraliarevival.com\nauth.inc\nautofaq.ai\nautoplicity.com\navaamo.com\navads.live\n"
  "avads.net\navantisvideo.com\navito.ru\navmws.com\navplayer.com\nawdeliverynet.com\naweber.com\nawin1.com\n"
  "awmcdn.net\nawoo.org\nawpya.com\nax5.co\naxept.io\naxgbr.com\naxis-marketplace.com\naxon.ai\n"
  "axonix.com\nay.delivery\nayads.co\nazerion.com\nazshopp.com\nazure.com\nb0e8.com\nb2c.com\n"
  "b7510.com\nb9k4b9o7hlv1ml.cfd\nbackmarket.io\nbadlandlispyippee.com\nbaidu.com\nbaidustatic.com\nbambuser.com\nbance.jp\n"
  "bangchak.co.th\nbankingbloatedcaptive.com\nbannerflow.net\nbaqend.com\nbartererfaxtingling.com\nbashirian.biz\nbbrdbr.com\nbce.ca\n"
  "bcebos.com\nbdg.com\nbeeg.porn\nbeehiiv.com\nbeeline.ru\nbeesads.com\nbeesratyou.com\nbelk.com\n"
  "bescore.com\nbesoccerapps.com\nbestcontentwork.top\nbestreviews.com\nbetrad.com\nbetwayafrica.com\nbetweendigital.com\nbeyondwickedmapping.org\n"
  "bfmio.com\nbgbstatic.com\nbidberry.net\nbidence.net\nbidgear.com\nbidgx.com\nbidmatic.io\nbidmyadz.com\n"
  "bidpapers.com\nbidr.io\nbids.ws\nbidster.net\nbidstreamserver.com\nbidswitch.net\nbidsxchange.com\nbidsxplayer.com\n"
  "bidsystem.ai\nbidtheatre.com\nbidvol.com\nbigavideos.com\nbigcrunch.com\nbigidcmp.cloud\nbigpoint.net\nbildsoectoph.com\n"
  "bilibili.com\nbing.com\nbing.net\nbirdpriceall.com\nbiscuitbox.net\nbitmovin.com\nbitrix.info\nbitrix24.ru\n"
  "bitsighttech.com\nbizible.com\nbizibly.com\nbizrate.com\nbizris.com\nbizspring.net\nbk6bba-resources.com\nblackcrow.ai\n"
  "blackfire.io\nblackhawknetwork.com\nblacktoon66.com\nblazingserver.net\nblcdog.com\nbliink.io\nblis.com\nblismedia.com\n"
  "blockifyapp.com\nbloomreach.com\nbluebillywig.com\nbluecava.com\nblueconic.net\nbluecore.com\nbluehost.com\nbluetrafficstream.com\n"
  "blushafter.com\nbn.nr\nbn5x.net\nbobsleddomesticglandular.com\nbollyocean.com\nbongacams.com\nbotfaqtor.ru\nbotmaker.com\n"
  "botman.ninja\nbotnot.io\nbounceexchange.com\nbouncex.net\nboxypluckunrelated.com\nbqstreamer.com\nbraintreegateway.com\nbranch.io\n"
  "brand-display.com\nbrandcdn.com\nbrandlock.io\nbrandmetrics.com\nbreadpayments.com\nbrealtime.com\nbrenavmi.in\nbrevo.com\n"
  "bricks-co.com\nbrightcove.net\nbrightdata.com\nbrilliantchap.com\nbrilliantcollector.com\nbrilliantlocco.com\nbringads.ru\nbroadstreetads.com\n"
  "browser-intake-datadoghq.com\nbrowser-intake-datadoghq.eu\nbrowser-intake-us3-datadoghq.com\nbrowser-intake-us5-datadoghq.com\nbrowsiprod.com\nbrsrvr.com\nbs-dante.ru\nbsky.app\n"
  "btloader.com\nbttrack.com\nbtttag.com\nbucketlistbob.com\nbugherd.com\nbullionglidingscuttle.com\nbumlam.com\nbundlemoviepumice.com\n"
  "bunny.net\nbuzzfighter.com\nbuzzoola.com\nbxtag.com\nbydata.com\nbyracucosopenu.com\nbyroundprince.com\nbyside.com\n"
  "bytedance.com\nbzcclandlord.com\nc00da2508c.com\nc212.net\nc3tag.com\ncadent.com\ncafemedia.com\ncalltouch.ru\n"
  "cam4.com\ncambaddies.com\ncampfirecroutondecorator.com\ncams.gratis\ncamsoda.com\ncapcom.gg\ncapra.solutions\ncaprofitx.com\n"
  "capterra.com\ncapturehighered.net\ncarbonfeverthink.com\ncaroda.io\ncarrotquest.app\ncartstack.com\ncasalemedia.com\ncatchmetrics.io\n"
  "catsnetwork.ru\ncbonds.ru\ncbox.ws\ncbso.uk.net\ncbx-rtb.com\nccaiplatform.com\nccgateway.net\ncctv.com\n"
  "cdn-fc.com\ncdn-net.com\ncdnfonts.com\ncdnwidget.com\nceltra.com\ncestosnumber.com\nchaatwallas.com\nchagnougroalry.net\n"
  "chaitin.com\nchannel.io\nchannelexco.com\nchartbeat.net\nchase.com\nchaseherbalpasty.com\nchat2desk.com\nchatango.com\n"
  "chatbot.com\nchatling.ai\nchatplus.jp\nchaturbate.com\nchatwoot.com\ncheqzone.com\nchestgoingpunch.com\nchilipiper.com\n"
  "chimpstatic.com\nchmsrv.com\nchnsrv.com\nchocolateplatform.com\nchubbyexemplaryhardiness.com\ncintnetworks.com\ncisco.com\ncitadelpathstatue.com\n"
  "citiservi.es\ncity-news.it\ncitydsp.com\ncitynews.ovh\ncivicscience.com\nck-ie.com\nclairedefermat.com\nclammyendearedkeg.com\n"
  "clarip.com\nclarity.ms\nclarium.io\nclaydar.com\nclean.gg\ncleanmediaads.com\ncleanmediaadserver.com\ncleansasve.com\n"
  "cleantalk.org\nclearbit.com\nclearnview.com\nclearout.io\ncleverwebserver.com\nclickadu.com\nclickadu.net\nclickagy.com\n"
  "clickcease.com\nclickcertain.com\nclickfraud.ru\nclickiocdn.com\nclickocean.io\nclickon.kr\nclickonometrics.pl\nclicktale.net\n"
  "clicktivatedstudio.com\nclicktripz.com\nclientgear.com\nclientside-collector-614357087518.us-central1.run.app\nclinch.co\nclink.cn\nclipcentric.com\nclipro.tv\n"
  "clips4sale.com\nclive.cloud\nclladss.com\nclmbtech.com\nclnmde.com\nclobberprocurertightwad.com\ncloudflareinsights.com\ncloudfrant.net\n"
  "cloudpayments.ru\ncluep.com\nclvrads.com\ncm360capture-7g5w7ywcuq-rj.a.run.app\ncncenter.cz\ncnn.com\ncnnd.vn\ncnt.my\n"
  "cnzz.com\ncoconts.com\ncoffeefire.net\ncoframe.com\ncog-tr101.com\ncognigy.ai\ncognitivlabs.com\ncohesionapps.com\n"
  "coinbase.com\ncollectiveaudience.co\ncollegenet.com\ncolorsonchain.com\ncolossusssp.com\ncomagic.ru\ncomanicilikeiste.com\ncomeet.co\n"
  "cometlytrack.com\ncomm100.io\ncommander1.com\ncommentcamarche.com\ncompany-target.com\nconcert.io\nconde.digital\ncondenastdigital.com\n"
  "condorx.io\nconnatix.com\nconnect.aws\nconnectad.io\nconnectedinteractive.com\nconnecto.io\nconnextra.com\nconsent.studio\n"
  "consentag.eu\nconstantcontact.com\nconsumerdebtnegotiation.com\ncontanuity.com\ncontentabc.com\ncontentdsp.com\ncontentexchange.me\ncontentinsights.com\n"
  "contentsfeed.com\ncontentsquare.net\ncontextads.live\ncontextweb.com\ncontimo.app\ncontineljs.com\ncontobox.com\nconversionsapigateway.com\n"
  "convertexperiments.com\nconvertful.com\nconviva.com\ncookie-script.com\ncookiebot.com\ncookiechimp.com\ncookiefirst.com\ncookiepro.com\n"
  "cookiesync-is.com\ncookieyes.com\ncoolretargeting.com\ncoomeet.com\ncoosync.com\ncootlogix.com\ncopper6.com\ncorewebvitals.io\n"
  "coupang.com\ncoveo.com\ncoverdistilltile.com\ncpex.cz\ncpmstar.com\ncpx.to\ncquotient.com\ncr-proxy.com\n"
  "cr-relay.com\ncrazyegg.com\ncreatejs.com\ncreative-serving.com\ncreativecdn.com\ncreativecommons.org\ncreepy-frame.com\ncribnotes.jp\n"
  "crisp.chat\ncriteo.com\ncriteo.net\ncrittereasilyhangover.com\ncrme7srv.com\ncrsspxl.com\ncrwdcntrl.net\ncsdata3.com\n"
  "csp.withgoogle.com\nctnsnet.com\nctobsnssdk.com\nctrltech.ai\nculsucqivn.in\nculturaltracking.ru\ncupbearergrowllurch.com\ncuralate.com\n"
  "curiousmetal.com\ncurtarra.com\ncustomer.io\ncwi.re\ncwv.io\ncxense.com\ncxpublic.com\nd2-apps.net\n"
  "d2c.ne.jp\nd41.co\nd4e6b5b835.com\ndaangn.com\ndable.io\ndadata.com.br\ndailymail.co.uk\ndarkpetalia.com\n"
  "darks.live\ndarnobedienceupscale.com\ndashfi.dev\ndashly.app\ndata4.net\ndatadoghq.com\ndatadome.co\ndatadrivenpromotion.com\n"
  "datafront.co\ndatafyhq.com\ndatago.ru\ndatah04.com\ndatas3ntinel.com\ndatasteam.io\ndatatables.net\ndaum.net\n"
  "dc-tag.jp\ndcard.tw\ndcloud.net.cn\nddli.jp\nddmdp.net\nddos-guard.net\ndealer-leads.ca\ndebugbear.com\n"
  "decagon.ai\ndecibelinsight.net\ndeductgreedyheadroom.com\ndeep.bi\ndeepintent.com\ndefybrick.com\ndejam.net\ndeliveryhero.net\n"
  "delivra.com\ndemandbase.com\ndemandingoverdriveunthread.com\ndemandscience.com\ndeputizepacifistwipe.com\ndesipearl.com\ndetiknetwork.com\ndetoxifylagoonsnugness.com\n"
  "devconops.com\ndiagramjawlineunhappy.com\ndialpad.com\ndianomi.com\ndigicert.com\ndiginetica.net\ndiginpat.com\ndigital-services.solutions\n"
  "digitalaudience.io\ndigitalcamp.co.kr\ndigitalcaramel.com\ndigitaleast.mobi\ndigitalfirstmedia.com\ndigitalks.az\ndigitaltarget.ru\ndigitalvideoplatform.com\n"
  "directadvert.ru\ndireqt.ai\ndiscord.com\ndiscordapp.com\ndiscordapp.net\ndisqus.com\ndivisiondrearilyunfiled.com\ndiwhuteshu.com\n"
  "dmca.com\ndmm.co.jp\ndmm.com\ndmpxs.com\ndmrtx.com\ndmsik.com\ndmxleo.com\ndnacdn.net\n"
  "dnb.com\ndoceree.com\ndocodoco.jp\ndocomo.ne.jp\ndodgyfactoidprecut.com\ndoem-0tpdlqj.com\ndonordrive.com\ndoppiostreams.com\n"
  "dotdigital-pages.com\ndotmetrics.net\ndotmetrics.rocks\ndotomi.com\ndoubleclick.uk.net\ndoubleverify.com\ndoyoudi.com\ndpmsrv.com\n"
  "dreamserve.dev\ndrift-pixel.ai\ndriftingchef.com\ndriftpixel.live\ndriverhugoverblown.com\ndropboxusercontent.com\ndscgirls.live\ndscsrv.com\n"
  "dsfmzp.com\ndsspn.com\ndst82e.com\ndsuntq.com\ndsx827.com\ndsxmn0.com\ndtexgc.com\ndtmtdc.com\n"
  "dtsan.net\ndtscdn.com\ndtscout.com\ndtssrv.com\ndtstmio.com\ndunsregistered.com\ndurunetwork.com\nduskparlor.com\n"
  "dv.tech\ndweokbdaxsr.in\ndxmdp.com\ndxtech.ai\ndynamicyield.com\ndynatrace.com\ne-goi.com\ne-planning.net\n"
  "e-rasaneh.ir\ne-volution.ai\ne6ui8pc.com\ne7cod.com\neacdn.com\neagle-insight.com\nearmuffpostnasalrisotto.com\nearringsatisfiedsplice.com\n"
  "ebay.com\nebayadservices.com\nebis.ne.jp\nebxcdn.com\necal.com\neclick.vn\neconda-monitor.de\ned-sys.net\n"
  "edgetag.io\nediemidnightzombies.com\nedigitalsurvey.com\nednplus.com\neechicha.com\neffirst.com\negain.cloud\negocdn.com\n"
  "egotisticexcavateplywood.com\neigene.io\nekcs.us\nelementwidget.com\nelevenlabs.io\neln3ax.com\nelnnap.com\nelnod8.com\n"
  "elonreptiloid.com\neloqua.com\nelowriderst.com\neltiempo.co\nembed.ly\nembedly.com\nemberhush.com\nemberreel.com\n"
  "empowerlocal.co\nemxdgt.com\nendlesshandbaglinked.com\nendowmentoverhangutmost.com\nengage-x.io\nenomotia.com\nenrtx.com\nensighten.com\n"
  "enviou.com.br\nenzymic.co\nepidermispushupvariable.com\neqads.com\nequally.ai\nequitystory.com\nerate.co.il\nergadx.com\n"
  "erodiumblanc.com\neskimi.com\nesm1.net\nesnlocco.com\nesportesdasorte.bet.br\nessencereferencetummy.com\netargetnet.com\netfflows.com\n"
  "etracker.com\netracker.de\netrade.com\neulerian.net\neum-appdynamics.com\neunow4u.com\neventim.com\neveresttech.net\n"
  "everlit.audio\nevolok.net\nevorra.net\nevyy.net\newdcloud.com\nexcavatenearbywand.com\nexco-pb.com\nexdynsrv.com\n"
  "exelator.com\nexitbee.com\nexoclick.com\nexosrv.com\nexperianmatch.info\nextmanagers.com\nextremereach.io\neyeota.net\n"
  "ezoic.com\nezoic.net\nezojs.com\nfacct.ru\nfacebook.net\nfactors.ai\nfam-8.net\nfam-ad.com\n"
  "farawayinstallation.com\nfarflung-switch.com\nfastcmp.com\nfatmedia.io\nfawnlux.com\nfbot.me\nfeathr.co\nfeatureassets.org\n"
  "featuregates.org\nfedoq.com\nfedy.io\nfeedad.com\nfeedify.info\nfeedify.net\nfeedmob.biz\nfeednews.com\n"
  "feewuptaurugri.net\nfegekejynewyhe.com\nfermataintima.com\nferoot.com\nfetnet.net\nffbbbdc6d3c353211fe2ba39c9f744cd.com\nfh-wgt.com\nfhcdngroup.online\n"
  "fifa.com\nfigpii.com\nfilmy4kat.xyz\nfind-searcher.com\nfinpri.com\nfirst-id.fr\nfirstimpression.io\nfirstview.gr\n"
  "fishboardcrew.com\nfishrobotflower.com\nfixidle.com\nflashb.id\nflashtalking.com\nflaticon.com\nflipdesk.workers.dev\nflipp.com\n"
  "flirtify.com\nflocdn.com\nflocktory.com\nflowcode.com\nflowplayer.com\nfloxis.tech\nflux.jp\nfly.codes\n"
  "flyingpress.com\nfmlabsonline.com\nfocas.jp\nfontshare.com\nfootbathmockerpurse.com\nfordonny.com\nforethought.ai\nformalhood.com\n"
  "formassembly.com\nformelamulae.com\nforroundprince.com\nforscprts.com\nforseasky.com\nforter.com\nfouanalytics.com\nfout.jp\n"
  "fpjs.io\nfpjscdn.net\nfpnpmcdn.net\nframer.com\nfranecki.net\nfraud0.com\nfraudblocker.com\nfreespee.com\n"
  "freestrip.chat\nfreshpaint-impression.com\nfreshstore.cloud\nfrosmo.com\nfrozenpayerpregnant.com\nfrvr.com\nfsrv.io\nfst.onl\n"
  "ftd.agency\nfullstory.com\nfunkedigital.de\nfunmora.com\nfunnelfuel.io\nfunnelytics.io\nfuseplatform.net\nfusioncdn.com\n"
  "futureplc.com\nfv9.xyz\nfwpixel.com\nfxiaoke.com\ng0d3b168877381-hvq24xlv4a-uc.a.run.app\ng2.com\ngaconnector.com\ngacraft.jp\n"
  "gaii.ai\ngamecontent.io\ngammaplatform.com\ngamoshi.io\ngarlicice.store\ngartner.com\ngatorapi.com\ngaug.es\n"
  "gayporn.live\ngbqofs.io\ngbss.io\ngcprivacy.com\ngcprivacy.id\ngdeslon.ru\ngear-hub.ru\ngeckochat.io\n"
  "geistm.com\ngemius.pl\ngeniee.jp\ngenieesspv.jp\ngeniusmonkey.com\ngentle-report.com\ngentlefieldpattern.com\ngeoedge.be\n"
  "geoip-js.com\ngeoproapp.com\nget4click.ru\ngetads.ru\ngetallmedia.com\ngetblue.io\ngetcam4.com\ngetclicky.com\n"
  "getdrip.com\ngetletterpress.com\ngetlimy.ai\ngetnitropack.com\ngetpublica.com\ngetresponse.com\ngetrockerbox.com\ngetseam.ai\n"
  "getsitecontrol.com\ngetsitectrl.com\ngetsmartcontent.com\ngettopple.com\ngetwarmly.com\ngetyourguide.com\ngez.io\ngiosg.com\n"
  "giraff.io\ngist.ai\ngivebutter.com\ngivemelink.cc\ngjigle.com\ngladysway.com\nglassboxdigital.io\nglessorgoum.com\n"
  "glia.com\ngliacloud.com\ngliastudios.com\nglimmersmugglingsullen.com\nglobalsign.com\nglobalsiteanalytics.com\nglomex.com\nglotgrx.com\n"
  "glove.fit\ngml-grp.com\ngmo-cybersecurity.com\ngmossp-sp.jp\ngmxes.com\ngnetrtb.com\ngnezdo.ru\ngnezdo2.ru\n"
  "gnnxes.com\ngo2net.com.ua\ngoadopt.io\ngoadservices.com\ngobankingrates.com\ngodkc.com\ngodsave.lgbt\ngoinstore.com\n"
  "gokwik.co\ngokwik.io\ngonreommon.com\ngoogle.be\ngoogle.ca\ngoogle.co.in\ngoogle.de\ngoogle.fr\n"
  "googleadservices.com\ngooglesyndication.com\ngosimplr.com\ngostatera.com\ngosuslugi.ru\ngotolstoy.com\ngpm-ssp.ru\ngpmdata.ru\n"
  "gptbots.ai\ngrancursosonline.com.br\ngrandiose-object.com\ngranify.com\ngrape.media\ngravitec.net\ngravito.net\ngreencolumnart.com\n"
  "greencolumnblog.com\ngreentrafsa.com\ngreylabeldelivery.com\ngridsumdissector.com\ngroovinads.com\ngroup-ib.com\ngroupe-ldlc.com\ngrowingio.com\n"
  "growplow.events\ngrowthbuddy.app\ngrozgpage.click\ngrxchange.gr\ngsitrix.com\ngsspat.jp\ngssprt.jp\ngtm-server-side-midia-prod-cthqdrhrsa-tl.a.run.app\n"
  "guance.com\nguarantee-cdn.com\nguidegeek.com\nguidepaparazzisurface.com\ngukahdbam.com\ngumgum.com\ngunosy.com\nguoshipartners.com\n"
  "gyazo.com\nh-cdn.com\nh-f-a-4.com\nhackle.io\nhandsomelythumb.com\nhappierleads.com\nhappyleafmotion.com\nhatena.ne.jp\n"
  "havasedge.com\nhbrd.io\nhcn.health\nhdbkome.com\nhdbtop.com\nhdslb.com\nhdtube.porn\nhe7ll.com\n"
  "headlinesplus.com\nhealthroundprince.com\nheapanalytics.com\nheatmapcore.com\nhelcoiduncity.com\nhengam.io\nhentaigold.net\nherbgreencolumn.com\n"
  "herbstarsbuilding.com\nhexagon-analytics.com\nheyday.io\nheyhalda.com\nheytapmobi.com\nhhkld.com\nhideousplay.com\nhighcharts.com\n"
  "hihonor.com\nhinet.net\nhisavana.com\nhistats.com\nhit.ua\nhmstats.com\nhockeystack.com\nholahupa.com\n"
  "holid.io\nholmesmind.com\nhostinger.com\nhot-india.com\nhotjar.com\nhotjar.io\nhp.com\nhrzn-nxt.com\n"
  "hs-analytics.net\nhs-banner.com\nhs-data.com\nhs-sites-eu1.com\nhs-sites-na2.com\nhs-sites.com\nhsforms.com\nhtplayground.com\n"
  "hubspot.com\nhubspot.net\nhubspotvideo.com\nhubvisor.io\nhufevuwoketujy.com\nhumblytics.com\nhushly.com\nhybrid.ai\n"
  "hypelab.com\nhyr.so\nhyros.com\ni-mobile.co.jp\ni2ad.jp\ni3f2.net\nia-dmp.com\nia.box\n"
  "ib-ibi.com\nibruce.info\nicarasia.com\nicexyz.com\nicfcdn.com\niconvert.network\nid5-sync.com\nidealmedia.io\n"
  "idgesg.net\nidio.co\nidnes.cz\nidsequoia.ai\niesnare.com\nigaw.io\nigodigital.com\niheart.com\n"
  "iid.jp\niionads.com\nilan.gov.tr\niloptrex.com\nim-apps.net\nim.cz\nimagecutie.com\nimages-home.com\n"
  "imedia.cz\nimghosts.com\nimgzm.com\nimpact-ad.jp\nimpact.com\nimpactify.media\nimpactserving.com\nimpct.site\n"
  "imperva.com\nimrworldwide.com\nimtwjwoasak.com\nin-smart.cn\ninappstory.ru\nincognia.com\nincontact.com\nincrementxserv.com\n"
  "indexww.com\nindiatimes.com\nindoleads.com\ninfeng.site\ninfinigrow.com\ninfinity-tracking.net\ninflu2.com\ninfogram.com\n"
  "infolinks.com\ninfostation.digital\ninfox.ru\ninfox.sg\ninfusionsoft.app\ninfusionsoft.com\ningage.tech\niniquegearbox.com\n"
  "inmobi-choice.io\ninmobi.com\ninmobiapis.com\ninnity.com\ninnocraft.cloud\ninnovid.com\ninppcdn.com\ninpref.com\n"
  "inpwrd.net\ninsent.ai\ninsiad.com\ninside.chat\ninsiderdata360online.com\ninsight-x.tech\ninsightexpressai.com\ninsightly.services\n"
  "insisdomwitered.com\ninstagram.com\ninstana.io\ninstaread.co\ninsticator.com\ninstiengage.com\ninstreamvideo.ru\ninsurads.com\n"
  "intelligems.io\nintellimize.co\nintellimizeio.com\nintentiq.com\nintentsify.io\ninteractive-circle.jp\nintercomcdn.eu\nintergient.com\n"
  "interia.pl\ninterworksmedia.co.kr\nintimatediary.com\nintrack.ir\ninvestingchannel.com\ninvestis.com\ninvestisdigital.com\ninvoca.net\n"
  "invol.co\nioam.de\niocnt.net\niol.it\nionos.com\niovation.com\nip2c.net\nipblocker.io\n"
  "iperceptions.com\nipify.org\nipinyou.com\nipmeta.io\niportal.ru\nipredictive.com\nipresso.pl\niprom.net\n"
  "iqm.com\niqzone.com\niqzonertb.live\nirs03.com\niseaskies.com\nisolatedovercomepasted.com\nispot.tv\nisstarsbuilding.com\n"
  "istudiosg.com\nitalia.it\niteratehq.com\nitsfogo.com\nitskiddien.club\nitstarsbuilding.com\nizooto.com\njackofftome.com\n"
  "jam.dev\njanitorprecisiontrio.com\njanusaent.com\njcphi.com\njebbit.com\njennydanny.com\njerkmate.com\njhnwr.com\n"
  "jivo.ru\njivosite.com\njivox.com\njixie.io\njmosl.com\njoin-stories.com\njoinsubtext.com\njollyoutdoorjogger.com\n"
  "journaldesfemmes.com\njournaldunet.fr\njoy-pepsico.eu\njp1media.com\njsrdn.com\njubnaadserve.com\njuicer.cc\njuicyads.com\n"
  "jundzeaqsodl.in\njuneworewyjyna.com\njunior-shine.com\njustpremium.com\njustwatch.com\njwplatform.com\njwplayer.com\njwpltx.com\n"
  "k-analytix.com\nk12insight.com\nk5a.io\nkaching.eu.com\nkaiu-marketing.com\nkaizenplatform.net\nkakao.com\nkakaocdn.net\n"
  "kaltura.com\nkantar.com\nkapa.ai\nkaptcha.com\nkargo.com\nkarte-edge.io\nkarte.io\nkcc0.com\n"
  "ketchcdn.com\nkeytiles.com\nkeywee.co\nkibibe.com\nkickfire.com\nkidsafe.com\nkimberlite.io\nkindredext.net\n"
  "kinklux.com\nkissmetrics.io\nkl-youniverse.com\nklarinsights.net\nklarnaevt.com\nklaviyo.com\nklear.com\nkleecks-stats.com\n"
  "klkmdsync.site\nklonenorm.com\nkmsmep.com\nknet.cn\nknotch.com\nknotch.it\nkntxy.com\nkoddi.com\n"
  "kombinat.digital\nkomdigi.go.id\nkoxuwurutihugi.com\nkqnoczl.com\nkrakenoptimize.com\nkrushmedia.com\nksapisrv.com\nksord.com\n"
  "kts.fox\nktxlytics.io\nkueezrtb.com\nkueezssp.com\nkurnhiafb.in\nkwai-pro.com\nkwai.net\nkwanzoo.com\n"
  "kwikmotion.com\nlabadena.com\nlacenocturne.com\nladsp.com\nladsp.jp\nlahscedteo.in\nlakesecure.com\nlatehush.com\n"
  "latinon.com\nleadid.com\nleadintel.io\nleadlab.click\nleadplace.fr\nleadplan.ru\nleadsrx.com\nleady.com\n"
  "ledl.net\nlemlist.com\nlemmadigital.com\nlemmatechnologies.com\nlemonpi.io\nlendingtree.com\nletras.mus.br\nletslinc.com\n"
  "letsporn.com\nletterrecoveryunplanted.com\nlfeeder.com\nlhmos.com\nliadm.com\nlibraryfacts.com\nlicdn.com\nlickora.com\n"
  "liftdsp.com\nlightboxapi.azurewebsites.net\nlijit.com\nlikeshop.me\nlikr.com.tw\nline.me\nlinkby.com\nlinkconnector.com\n"
  "linkedin.cn\nlinkedin.com\nlinkssp.ru\nlinksynergy.com\nlinktr.ee\nlinternaute.fr\nliquidus.net\nlistrakbi.com\n"
  "litix.io\nlitv.tv\nlivechat-files.com\nlivedoor.com\nlivedoor.jp\nlivedoor.net\nlivejasmin.com\nlivemarketshoppers.com\n"
  "livemediahost.com\nlivestt.co\nlivetex.me\nlivetex.ru\nlivex.ai\nljbwzlmlzzyky.top\nlmadps.jp\nlndata.com\n"
  "lnearn.com\nlngtd.com\nloadercdn.net\nlocker2.com\nlogger.co.kr\nloggly.com\nlogly.co.jp\nloopme.com\n"
  "loopme.me\nloopwidget.com\nlostwaxlab.com\nlotlinx.com\nlotus-dsp.ru\nlr-digital.de\nluckyorange.com\nluigisbox.com\n"
  "lunamedia.live\nlunamon.net\nluponmedia.com\nlura.live\nlushpalace.com\nluugy.com\nluxcdn.com\nluxnet.io\n"
  "luxnet.ua\nlwadm.com\nlytics.io\nm10s.io\nm6r.eu\nmacromill.com\nmadington.io\nmadurird.com\n"
  "maestra.io\nmagazines.com\nmagnetmail.net\nmagsrv.com\nmail.ru\nmailkit.eu\nmaillist-manage.eu\nmainetodaymedia.com\n"
  "mainroll.com\nmakehook.ws\nmanalyticshub.com\nmantis-intelligence.com\nmapixl.com\nmaptiler.com\nmarcus.com\nmarfeel.com\n"
  "marinsm.com\nmarketingcloudfx.com\nmarketiq.com\nmarketlinc.com\nmarktplaats.net\nmarphezis.com\nmarquiz.ru\nmaru-cdn.com\n"
  "marzaent.com\nmassariuscdn.com\nmasterworks.digital\nmateti.net\nmatheranalytics.com\nmathilde-ads.com\nmathtag.com\nmatomo.cloud\n"
  "mavrtracktor.com\nmaxfullad.com\nmaxmind.com\nmayzaent.com\nmaze.co\nmb-srv.com\nmbdippex.com\nmbidstorage.com\n"
  "mcclatchydc.com\nmci1.co.kr\nmcizas.com\nmcpuwpsh.com\nmczbf.com\nmeasureadv.com\nmedia-lab.ai\nmedia.net\n"
  "media6degrees.com\nmediaad.org\nmediacategory.com\nmediacorp.sg\nmediadash.ru\nmediadelivery.net\nmediafuse.com\nmediago.io\n"
  "mediagotechnology.com\nmediamathrdrt.com\nmediamixer.co.kr\nmediaplex.com\nmediarithmics.com\nmediasquare.fr\nmediatoday.ru\nmediav.com\n"
  "mediavine.com\nmediavitrina.ru\nmediawallahscript.com\nmediaworks.hu\nmedietall.no\nmedium.com\nmedtargetsystem.com\nmegagroup.ru\n"
  "megasportcasino.com\nmejewusodovuca.com\nmeli.com\nmelia.com\nmembrana.media\nmercadolibre.com\nmercadopago.com\nmercari.com\n"
  "merequartz.com\nmeritpages.com\nmessagebird.com\nmeteoblue.com\nmeteofor.com\nmetricswpsh.com\nmetrika-informer.com\nmetrike.com.br\n"
  "metrix.az\nmetv.com\nmewcdn.online\nmfadsrvr.com\nmfilterit.net\nmfk-network.com\nmg2insights.com\nmgaru.dev\n"
  "mgid.com\nmi.com\nmiaozhen.com\nmiceonme.com\nmicpn.com\nmicroad.jp\nmile.so\nmindbehind.com\n"
  "mindbox.ru\nmindtrip.ai\nmintegral.com\nminute-ly.com\nminute.ly\nmiqanfobx.in\nmirtesen.ru\nmisitemgr.com\n"
  "missena.io\nmixadvert.com\nmixpanel.com\nmixpo.com\nmiyuki-web.net\nmktoresp.com\nml-api.io\nml314.com\n"
  "mman.kr\nmmapiws.com\nmmcdn.com\nmmonline.io\nmmstat.com\nmmvideocdn.com\nmnaspm.com\nmncportal.id\n"
  "mobilefuse.com\nmobilewallet.cards\nmobkoi.com\nmobon.net\nmobtop.com\nmodoro360.com\nmodusygunaciro.com\nmoe.video\n"
  "moengage.com\nmoleculeservices.net\nmoloco.com\nmonacobeatles.com\nmonetate.net\nmonetixads.com\nmoneyoyo.org\nmonsido.com\n"
  "monsoonlassi.com\nmonsterjokes.com\nmonu.delivery\nmookie1.com\nmoonlighthathel.org\nmoonvelin.com\nmoorshoes.com\nmos.ru\n"
  "motu-teamblue.services\nmountain.com\nmouseflow.com\nmovavi.com\nmoviead55.ru\nmovingimage.com\nmparticle.com\nmpc-prod-21-1053047382554.us-central1.run.app\n"
  "mpc-prod-24-s6uit34pua-uw.a.run.app\nmpc-prod-27-s6uit34pua-uk.a.run.app\nmpeasylink.com\nmpio.io\nmplat-ppcprotect.com\nmpod.ch\nmpsuadv.ru\nmql5.com\n"
  "mrf.io\nmrkhub.com\nmrktmtrcs.net\nmtgroup.kr\nmts.ru\nmultstorage.com\nmwammijum.in\nmxptint.net\n"
  "mxradon.com\nmyavlive.com\nmygaru.com\nmyibtimes.com\nmypinata.cloud\nmypurecloud.com\nmypurecloud.com.au\nmypurecloud.de\n"
  "mysecurecloudhost.com\nmysynchrony.com\nmythad.com\nmytopf.com\nn10.xyz\nnabojo.xyz\nnajva.com\nnakanohito.jp\n"
  "namastedharma.com\nnamecheap.com\nnanda.vn\nnaos.ink\nnappyonsetstiffness.com\nnarrativ.com\nnarrative.io\nnate.com\n"
  "nativendo.de\nnaughtra.com\nnavattic.com\nnavdmp.com\nnaver.com\nnaverads.com\nnavyrecentuproot.com\nnbcuas.com\n"
  "nc0.co\nnelioabtesting.com\nnemedia.codes\nneo7x.com\nneodatagroup.com\nnetaddiction.tech\nnetinsight.co.kr\nnetnatives.com\n"
  "new-programmatic.com\nnewrelic.com\nnewsbreak.com\nnewscgp.com\nnewshunter.com\nnewsix.site\nnewsquestdigital.co.uk\nnewsroom.bi\n"
  "newtail.com.br\nnexinsight.com.ua\nnextdoor.com\nnextmillmedia.com\nnexverse.ai\nnexx360.io\nnhnace.com\nnielsen.com\n"
  "nineanalytics.io\nninetailed.co\nninthdecimal.com\nnitropay.com\nnmo-ep.nl\nnmrodam.com\nnodals.io\nnodeviro.com\n"
  "nofraud.com\nnoibu.com\nnoirpeach.com\nnominaltechno.com\nnordicdataresources.net\nnosierteens.com\nnotifyvisitors.com\nnotix.io\n"
  "noxiaohao.com\nnoxlust.com\nnr-data.net\nnrich.ai\nnsaudience.pl\nnsureapi.com\nnt.technology\nntesgsght.com\n"
  "ntvpforever.com\nnuance.com\nnucmhydicaw.in\nnudeopal.com\nnudeprism.com\nnui.media\nnxt-psh.com\nnyhizyjybawozi.com\n"
  "nytrng.com\noblush.com\nockrkyarvmuc.in\nocmhood.com\nocmthood.com\nocto25.me\noctopuspop.com\noctotracking.com\n"
  "oddsserve.com\nodi6.online\nodqghulazoz.in\nofgreencolumn.com\nohmy.bid\nojrq.net\nok.ru\nokcoin.com\n"
  "olnl.net\nom-meta.com\nomappapi.com\nomegatheme.com\nomgrmn.tw\nomguk.com\nomni-dex.io\nomniconvert.com\n"
  "omnidesk.ru\nomnisegment.com\nomnitagjs.com\nomtrdc.net\nonaudience.com\noncehuman.game\nonclckinp.com\nonclckpop.com\n"
  "onclmng.com\noneadtag.com\nonechat.dev\nonef.pro\nonefootball.com\nonelink.me\nonescreen.ai\nonesdata.com\n"
  "onesignal.com\nonet.pl\nonetag-sys.com\nonetarget.ru\nonevision.com.tw\nonezapp.com\nonline-metrix.net\nonthe.io\n"
  "onyxafter.com\nopamarketplace.com\nopecloud.com\nopen-adsyield.com\nopenai.com\nopenfpcdn.io\nopenssp.ru\nopenweb.bid\n"
  "openweb.com\nopenwebmp.com\nopenwidget.com\nopenx.net\nopera.com\noperationchicken.com\nopinary.com\nopoxv.com\n"
  "oppa.media\nops.co\noptable.co\noptibase.io\noptidigital.com\noptimizely.com\noptimonk.com\noptvz.com\n"
  "oracleinfinity.io\norangeclickmedia.com\norbsrv.com\noriol.pro\nortb.net\nosano.com\notclick-adv.ru\notm-r.com\n"
  "ottadvisors.com\notto.de\nourdream.ai\nourmediashop.com\noutbrain.com\noutbrainimg.com\noutcomes.net\nouterbloom.com\n"
  "oval.id\noverjoyedbicycle.com\noverwolf.com\nowneriq.net\nownpage.fr\nowox.com\np24.hu\np7cloud.net\n"
  "pa-cd.com\npacplatform.net\npacvue.com\npages02.net\npages03.net\npagesense.io\npagorwzigarf.in\npangle-ads.com\n"
  "pangleglobal.com\npanxo-sys.com\npardot.com\nparsely.com\npartnerz.ai\npatpkutfij.in\npbbl.co\npbsadverxo.com\n"
  "pbstck.com\npbxai.com\npdscrb.com\npeachhush.com\npeachparlour.com\npeachreel.com\npecannerous.com\npecantinglytripod.com\n"
  "peer-39.com\npemsrv.com\npenguin888.xyz\npeoplebrain.net\npercycle.com\nperfdrive.com\nperformax.cz\nperformoo.com\n"
  "permutive.app\npermutive.com\npetatebors.com\npexels.com\npgammedia.com\npgamrtb.com\npgs.io\nphbscr.com\n"
  "phoenix-widget.com\nphonandroid.com\nphotorank.me\nphywi.org\npickrr.com\npingbp.com\npinklion.io\npinterest.com\n"
  "pippio.com\npiwik.pro\npixad.com.tr\npixfuture.com\npixlee.co\npixlee.com\nplaced.com\nplaydigo.com\n"
  "playground.xyz\nplaystream.media\nplaywire.com\nplesk.com\nplsgotoasg.com\nplushcine.com\nplushcinema.com\nplushcinfafema.com\n"
  "pm-serv.co\npm-srv.co\npmbmonetize.live\npmweb.com.br\npndoms.com\npodscribe.com\npointmediatracker.com\npolaris.me\n"
  "polskapress.pl\npolymarket.com\npopin.cc\npopulartooth.com\npopupmaker.com\npornlist.tv\nportal101.cn\npositive-ads.com\n"
  "post-view.com\npostaffiliatepro.com\nposthog.com\npostindustria.com\npostmedia.app\npostrelease.com\npostscript.io\npowerad.ai\n"
  "powerapps.com\npowerreviews.com\npowerrobotflower.com\npowerstarsbuilding.com\nprandolisto.com\nprdredir.com\nprebidcache.com\nprebidserver24.azurewebsites.net\n"
  "prebrid.tv\nprefixbox.com\npremiumads.com.br\nprensaiberica.es\npresage.io\npresentdust.com\nprimecaster.net\nprimis.tech\n"
  "privacy-center.org\nprivy.io\nprnewswire.com\npro-market.net\nprod-dfm-proxy-connext.azurewebsites.net\nprod-forum-proxy-connext.azurewebsites.net\nprod-masthead-proxy-connext.azurewebsites.net\nprodmp.ru\n"
  "prodregistryv2.org\nproducthunt.com\nprogramattik.com\nprogrammatica.com\nprogrammaticx.ai\nproject1service.com\npromolayer.io\npropensity-abm.com\n"
  "propensity.com\nproper.io\nprospectdesk.ai\nprotechts.net\nprotecmedia.com\nprotoroundprince.com\nprovesrc.com\nprtimes.jp\n"
  "prynxo.com\npsplugin.com\npszn.cz\nptgncdn.com\nptichoolsougn.net\npub.network\npubadx.one\npubfuture-ad.com\n"
  "pubguru.net\npubmatic.com\npubmine.com\npubnation.com\npubperf.com\npubrise.ai\npubtrky.com\npulsehush.com\n"
  "punchmedia.ru\npurechat.com\npush-sdk.com\npushnami.com\npushpushgo.com\npushub.net\npushwoosh.com\npvdpix.com\n"
  "px-cdn.net\npx-cloud.net\npxaction.com\npxchk.net\npxf.io\npxltag.com\npxltgr.com\npyrolust.com\n"
  "pyrus.com\nq-bid.ru\nq2s15.com\nq4web.com\nqcloud.com\nqiota.com\nqiyukf.com\nqlitics.com\n"
  "qntm.it.com\nqntm.pro\nqntv.io\nqortex.ai\nqq.com\nqualified.com\nquantarelay.net\nquantcount.com\n"
  "quantserve.com\nquantumdex.io\nquantumgraph.com\nquantummetric.com\nquestionpro.com\nquiq-api.com\nqumucloud.com\nquotiq.ru\n"
  "qvdt3feo.com\nqwerty24.net\nr-ad.ne.jp\nr2b2.cz\nr2b2.io\nraceusid.com\nrageagainstthesoap.com\nrakuten.co.jp\n"
  "rakuten.com\nrambler.ru\nrapidedge.io\nrapidresultsearch.com\nrapidspike.com\nrat.xxx\nraygun.io\nrayjump.com\n"
  "rbstsystems.live\nrcsobjects.it\nrcvlink.com\nrdstation.com.br\nreachdata.live\nrealsrv.com\nrealxgirls.com\nreamaze.io\n"
  "recapture.io\nreceptivity.io\nreddit.com\nredprn.com\nreebr.com\nreemo-ad.jp\nref-r.com\nreffection.ru\n"
  "refinery89.com\nreg.ru\nreichelcormier.bid\nrekai.se\nrelaido.jp\nrelap.io\nrelateddigital.com\nrelay.cool\n"
  "relevant-digital.com\nrenamereptiliantrance.com\nrentracks.jp\nreo.dev\nrequestmetrics.com\nresetdigital.co\nresetsrv.com\nreson8.com\n"
  "respond.io\nresponsiveads.com\nresultsfastfind.com\nretailrocket.ru\nretargetly.com\nretarglow.com\nrevcontent.com\nreviews.io\n"
  "revive-adserver.net\nrevjet.com\nrezync.com\nrfihub.com\nria.ru\nriamiavid.com\nrichaudience.com\nriddle.com\n"
  "ringcentral.com\nringieraxelspringer.tech\nriotgames.com\nriskified.com\nrkdms.com\nrkv1.com\nrlcdn.com\nrlets.com\n"
  "rmbl.ws\nrmhfrtnd.com\nrmishe.com\nrmzsglng.com\nrndskittytor.com\nrnengage.com\nrobbyporn.com\nrobee.tech\n"
  "roddtenible.com\nroeye.com\nroimediaconsultants.com\nroivenue.com\nrokt-api.com\nrokt.com\nronracepub.com\nroof14.com\n"
  "rougthatsidhe.org\nroundprincemusic.com\nroundprincethere.com\nroute-fifty.com\nroutr.link\nrpctrk.com\nrqtrk.eu\nrtactivate.com\n"
  "rtb-oveeo.com\nrtb-stack.com\nrtb-stellormedia.com\nrtb.mx\nrtbadserv.com\nrtbscale.com\nrtbsuperhub.com\nrtbsystem.com\n"
  "rtbwave.com\nrtbwise.com\nrtgsystemsync.com\nrtmark.net\nrubiconproject.com\nrubyblu.com\nrubynocturne.com\nrudo.video\n"
  "rugfrfji.win\nrulive.ru\nrum.hlx.page\nrumble.com\nrumbleapp.gg\nrumt-sg.com\nrumt-us.com\nrumt-zh.com\n"
  "runative-syndicate.com\nrussismvarsha.com\nrutarget.ru\nrutube.ru\nrvapps.io\ns-onetag.com\ns2517.com\ns3xified.com\n"
  "s4p.jp\nsaaas.com\nsaambaa.com\nsaasexch.com\nsabavision.com\nsadbaguette.com\nsafe-installation.com\nsafeopt.com\n"
  "salecycle.com\nsales-ninja.me\nsalesforce-sites.com\nsalesforce.com\nsalesloft.com\nsalesmanago.com\nsalesmanago.pl\nsalesmartly.com\n"
  "samba.tv\nsamplicio.us\nsamsung.com\nsankei-digital.co.jp\nsape.ru\nsardine.ai\nsascdn.com\nsatyrra.com\n"
  "sawneboenolic.com\nsber.ru\nsberbank.ru\nsbermarketing.ru\nsbrf.ru\nsc-static.net\nscalibur.io\nscarabresearch.com\n"
  "scaredslip.com\nscatec.io\nschwab.com\nscienceconnect.io\nscoota.co\nscorecardresearch.com\nscrippsdigital.com\nscriptintel.io\n"
  "scupio.com\nsdapi.io\nsddan.com\nsearchhub.io\nsearchiq.co\nsearchresultsworld.com\nseaskypro.com\nsecureaddisplay.com\n"
  "securedvisit.com\nsecureprivacy.ai\nsecurityannex.net\nsecuritymetrics.com\nsecuritytrfx.com\nseedtag.com\nseel.com\nseenthis.se\n"
  "segmel.com\nsegment.com\nsegmentstream.com\nsegmetrics.io\nsegreencolumn.com\nselectmedia.asia\nsellwild.com\nsemasio.net\n"
  "sendsay.ru\nsendtonews.com\nsensic.net\nsensorsdata.cn\nsentinelpro.com\nsentry.io\nsenzoriq.com\nseondf.com\n"
  "sequel.io\nseroundprince.com\nservebom.com\nservedbyadbutler.com\nservedxk.com\nservenobid.com\nserverbid.com\nservicebell.com\n"
  "serving-sys.ru\nsetupad.io\nsetupad.net\nsex4tokens.com\nsexad.net\nsexcash.com\nsexchatters.com\nsexfortokens.com\n"
  "sexlist.tv\nsextankmen.org\nsexvid.xxx\nseznam.cz\nseznamdiskuze.cz\nsf-insights.io\nshakingtacklingunpeeled.com\nshallspark.com\n"
  "sharafdg.com\nshareaholic.com\nshareasale.com\nsharechat.com\nsharethis.com\nsharethrough.com\nsharethru.com\nshb-sync.com\n"
  "shdid.me\nshgcdn3.com\nshiftdigitalapps.io\nshigotech.io\nshinobi.jp\nshinystat.com\nshinystat.it\nshiprocket.in\n"
  "shop.app\nshop.pe\nshopdirect.com\nshopfully.com\nshujupie.com\nsided.co\nsierra.chat\nsift.com\n"
  "siftscience.com\nsignalfx.com\nsignifyd.com\nsilkafter.com\nsilktide.com\nsilvermob.com\nsimpleanalyticscdn.com\nsimpli.fi\n"
  "simurg.app\nsinclairstoryline.com\nsingular.net\nsinparty.com\nsite.com\nsite24x7rum.com\nsite24x7rum.eu\nsiteblindado.com\n"
  "siteimproveanalytics.io\nsitejabber.com\nsitelock.com\nsitelytics.tech\nsitemana.com\nsitescout.com\nsjv.io\nskcrtxr.com\n"
  "skplanet.com\nsky.it\nsleeknote.com\nslgnt.eu\nslickstream.com\nsmaato.net\nsmadex.com\nsmart-bdash.com\n"
  "smart-digital-solutions.io\nsmart-id.ca\nsmartadserver.com\nsmartcallback.ru\nsmartclip.net\nsmartcustomer.com\nsmartfloralab.com\nsmarthint.co\n"
  "smartnews-ads.com\nsmartocto.com\nsmartrecognition.com\nsmartytech.io\nsmartytouch.co\nsmct.co\nsmct.io\nsmi2.net\n"
  "smi2.ru\nsmilewanted.com\nsmn.rs\nsmooch.io\nsmrtads.com\nsnackly.co\nsnapchat.com\nsnapwidget.com\n"
  "snigelweb.com\nsnitcher.com\nsnplow.net\nsnrbox.com\nsnsrsv.com\nsnssdk.com\nsnuffilm.com\nso.com\n"
  "sobot.com\nsocdm.com\nsocialdisplay.com\nsocialsend.net\nsoflopxl.com\nsoftbank.jp\nsojern.com\nsolarwinds.com\n"
  "solera.com\nsonobi.com\nsophi.io\nsorynna.com\nsoundcloud.com\nsoundestlink.com\nsources.network\nsovrn.com\n"
  "sp-gn.com\nsp-trk.com\nspamkill.dev\nspara.co\nsparkle0.com\nsparkloop.app\nsparrow.ru\nsparteo.com\n"
  "speakol.com\nspeedcurve.com\nspeee-ad.jp\nspellknight.com\nsphlabs.com\nspielsbeni.com\nspindl.link\nspiny.ai\n"
  "split.io\nspolecznosci.net\nsportradar.com\nsportradarserving.com\nspotify.com\nspotim.market\nspoutroserve.com\nsppopups.com\n"
  "sprig.com\nspringserve.com\nsprocket.bz\nspst1.com\nsputniknews.com\nsrf.ch\nsriracha.site\nsrv224.com\n"
  "srvmath.com\nsrvsynd.com\nssm.codes\nsso-fh.com\nstackadapt.com\nstacksocial.com\nstackup-ai.com\nstape.ai\n"
  "stape.biz\nstape.ca\nstape.cc\nstape.co\nstape.gl\nstape.io\nstape.ma\nstape.net\n"
  "stape.pw\nstape.st\nstape.us\nstape.vip\nstarsbuildingweb.com\nstartappnetwork.com\nstat.media\nstatad.ru\n"
  "statcounter.com\nstatic-segmentpool.com\nstatmedia.ru\nstatsig.com\nstatsigapi.net\nstay22.com\nstbid.ru\nsteelhousemedia.com\n"
  "stellarlabs.ai\nstickyadstv.com\nstnvideo.com\nstoic-media.com\nstorycards.co\nstorygize.net\nstreamrail.com\nstripchat.com\n"
  "stripchat.global\nstripchat.webcam\nstripchatgirls.com\nstripchats.io\nstrp.chat\nststandard.com\nsttsmntz.ru\nstupsouchig.com\n"
  "stx-track.com\nstyleaffinity.com\nstylitics.com\nstytch.com\nsugarcams.com\nsumologic.com\nsumome.com\nsundaysky.com\n"
  "sunmedia.tv\nsuntcontent.se\nsupechcopa.com\nsuperchat.live\nsuperchatlive.com\nsupplyframe.com\nsuprion.ru\nsurfcountor.com\n"
  "surveygizmo.com\nsurvicate.com\nsvk-native.ru\nsvtrd.com\nswaven.com\nsyftdata.com\nsync-service.net\nsyncbm.com\n"
  "syncingbridge.com\nsyrenis.com\nsyteapi.com\nsznplayer.cz\nt-idr.com\nt.co\nt13.io\ntaboola-display.com\n"
  "taboola.com\ntadex.id\ntagdelivery.com\ntagembed.com\ntaghike.com\ntagon.co\ntailtarget.com\ntailwindcss.com\n"
  "taiwanmedia.org\ntakingbackjuly.com\ntalkable.com\ntalkdeskapp.com\ntamgrt.com\ntandeminspector.com\ntangooserver.com\ntaobao.com\n"
  "tapad.com\ntapioni.com\ntapnative.com\ntappx.com\ntaptapnetworks.com\ntargetads.io\ntavoos.net\ntblcontent.com\n"
  "tcdwm.com\ntctm.co\ntds.bid\ntealiumiq.com\ntebrand.asia\ntechdsp.ru\ntechhub.co.kr\ntechlab-cdn.com\n"
  "technologyadvice.com\ntechnolutions.net\ntechnoratimedia.com\ntechtarget.com\nteepublic.com\ntelkomsel.com\ntemu.com\ntend-table.com\n"
  "tenmax.io\ntenor.com\nterminus.services\ntermly.io\nterrific-live-polls.web.app\ntesseradigital.com\nthe-ozone-project.com\ntheads.io\n"
  "theadx.com\ntheagenticx.ai\nthebestpaints.com\nthecas.xyz\ntheconversation.com\nthedd.online\ntheetheks.com\nthefitville.com\n"
  "thehotelsnetwork.com\nthenai.org\nthenewsbox.net\nthepointyspritesclub.com\ntheweathernetwork.com\nthisgreencolumn.com\nthisisdax.com\nthreads.com\n"
  "thrtle.com\nthtrck.com\nthunderhead.com\ntickaroo.com\ntidaltv.com\ntiktok.com\ntiktokv.us\ntiktokw.us\n"
  "tildaapi.com\ntingot.com\ntingyun.com\ntinkoff.ru\ntinuiti.com\ntinystory.xyz\ntk0x1.com\ntldw.me\n"
  "tmadsrv.com\ntncid.app\ntns-counter.ru\ntoadmash.net\ntoast.com\ntobsnssdk.com\ntogreencolumn.com\ntokopedia.com\n"
  "tolstoycomments.com\ntomi.ai\ntomlldahehun.org\ntonemedia.com\ntop.ge\ntop100.ru\ntoss.im\ntostarsbuilding.com\n"
  "toutiao.com\ntp88trk.com\ntpcserve.com\ntpdads.com\ntpmadsrv.com\ntpmn.co.kr\ntpmn.io\ntqanalytics.cc\n"
  "trackedweb.net\ntrackingplan.com\ntracookiepixel.xyz\ntradedoubler.com\ntradehouse.media\ntradingview-widget.com\ntraffaret.com\ntrafficbass.com\n"
  "trafficdok.com\ntrafficguard.ai\ntraffichaus.com\ntrafficjunky.com\ntraffmovie.com\ntrafmag.com\ntranscend.io\ntransparentedge.io\n"
  "traumatictrash.com\ntravelaudience.com\ntraversedlp.com\ntrck.house\ntreasuredata.com\ntremorhub.com\ntrendbuzz.to\ntrendemon.com\n"
  "trendmd.com\ntrialhd.com\ntribl.io\ntrickyrock.com\ntriptease.io\ntrkn.us\ntrkwwtarget.com\ntrmwidget.eu\n"
  "trs.cn\ntruculentrate.com\ntruefitcorp.com\ntruehits.in.th\ntrueleadid.com\ntruoptik.com\ntrustberrie.com\ntrustcommander.net\n"
  "trustdecision.com\ntrustedform.com\ntrustedsite.com\ntrustedstack.com\ntrustmary.io\ntrustpielote.com\ntrusttraff.com\ntrustx.org\n"
  "truthsocial.com\ntruvidplayer.com\ntrvdp.com\ntrygravity.ai\ntscprts.com\ntsdtocl.com\ntsyndicate.com\ntubexazimebeze.com\n"
  "tunefindforfans.com\nturbotargeting.io\nturn.com\ntvp.tv\ntvpage.com\ntvpixel.com\ntvs-pix.com\ntvspix.com\n"
  "tvsquared.com\ntwiago.com\ntwinrdengine.com\ntwitch.tv\ntwitchcdn.net\ntwitter.com\ntynt.com\ntypekit.net\n"
  "ubembed.com\nudesk.cn\nudmserve.net\nudzpel.com\nuidsync.net\nujet.co\nukankingwithea.com\nulinq.asia\n"
  "ulogin.ru\nultraomelette.com\numa.media\nun.org\nunblockia.com\nunboundcrm.com\nunbxd.io\nunbxdapi.com\n"
  "uncn.jp\nuncocleypercha.com\nundertone.com\nunfrizzpacinko.com\nunian.net\nunibuddy.co\nunidadeditorial.es\nunisender.com\n"
  "univtec.com\nunoadsrv.com\nunrulymedia.com\nuol.com.br\nupravel.com\nupremium.asia\nupscale.digital\nupscore.com\n"
  "upsellit.com\nupskittyan.com\nuptrendsdata.com\nuralweb.ru\nurekamedia.com\nus-central1-adsmovil-data-providers.cloudfunctions.net\nusabilla.com\nusablenet.com\n"
  "usatodaynetworkservice.com\nusbank.com\nusbrowserspeed.com\nusefathom.com\nuser.com\nuserback.io\nusergram.info\nuserled.io\n"
  "userreport.com\nuservoice.com\nusonar.jp\nusrpubtrk.com\nussp.io\nust-ad.com\nutiq-aws.net\nutraff.com\n"
  "uuidksinc.net\nuxfeedback.ru\nuxtweak.com\nvak345.com\nvaluad.io\nvaluecommerce.com\nvbqrzzrzazaew.top\nvdo.ai\n"
  "vector.co\nvelocityweather.com\nvelournight.com\nvelvetcine.com\nvenatusmedia.com\nvenlust.com\nvenusafter.com\nveonadx.com\n"
  "vercel-insights.com\nvertigovitalitywieldable.com\nvfgta.com\nviacom.tech\nviadata.store\nviads.com\nviavarejo.com.br\nvibe.co\n"
  "vic-m.co\nvidazoo.com\nvidcrunch.com\nvideoamp.com\nvideobaba.xyz\nvideonow.ru\nvideostep.com\nvidey.co\n"
  "vidgyor.com\nvidio.com\nvidoomy.com\nvidora.com\nvidverto.io\nvidzflow.com\nviewdeos.com\nvigo.one\n"
  "vigo.tech\nviously.com\nviqeo.tv\nviragocosech.com\nviralize.tv\nvirginmedia.co.uk\nvirgul.com\nvirtuoussoftware.com\n"
  "visilabs.net\nvisitor-analytics.io\nvisitorqueue.com\nvistarsagency.com\nvisually-io.com\nvisualstudio.com\nvisualwebsiteoptimizer.com\nvisx.net\n"
  "viverse.com\nvivodemisrentas.net\nvk-portal.net\nvk.com\nvk.ru\nvkvideo.ru\nvlstream.net\nvm5apis.com\n"
  "voiceflow.com\nvoipbuster.com\nvoisetech.com\nvolceapplog.com\nvolces.com\nvoltaxam.com\nvoxexchange.io\nvoxus.tv\n"
  "vqserve.com\nvrtcal.com\nvsnt.net\nvtex.com\nvtrk-auc86.com\nvuukle.com\nvuukle.net\nw4m.rs\n"
  "w55c.net\nwakuhyfeserucu.com\nwalletconnect.org\nwallkit.net\nwalls.io\nwalmart.com\nwaqool.com\nwayfair.com\n"
  "wayin.com\nwcfbc.net\nwebantenna.info\nwebengage.co\nwebengage.com\nwebeyez.com\nwebfxcapi.com\nweborama-tech.ru\n"
  "weborama.fr\nwebstats1.com\nwebterren.com\nwebtrafficsource.com\nwebtrekk.net\nwebtrends-optimize.com\nwebvisor.org\nwebvitalize.io\n"
  "weekli.de\nweglot.com\nweibo.com\nweiling.cn\nwemass.com\nwepowerconnections.com\nwewomedia.com\nwheelroot.com\n"
  "whireclogomod.com\nwhitesaas.com\nwhitetrafsa.com\nwhoas.xyz\nwhoisezh.com\nwholepagecache.com\nwicjkpage.casa\nwickedra.com\n"
  "widdimo.com\nwiderplanet.com\nwidgetbot.io\nwigongrti.in\nwinding-hurt.com\nwingify.net\nwingsmob.com\nwipe.de\n"
  "wisepops.com\nwisepops.net\nwithflowersea.com\nwizaly.com\nwknd.ai\nwolf-327b.com\nwomtp.com\nwondershare.cc\n"
  "wondershare.com\nwoopra.com\nwoorank.com\nworldshopping.global\nworldshopping.jp\nwp.com\nwp.pl\nwpmudev.com\n"
  "wptcd.com\nwt-eu02.net\nwtg-ads.com\nwugroansaghadry.com\nwurflcloud.com\nwwads.cn\nwysistat.com\nx-elephant.com\n"
  "x.com\nxad.com\nxansrv.com\nxclick.app\nxdeep.space\nxham.live\nxhamster.com\nxhamsterlive.com\n"
  "xhamsterlive.info\nxhamsterlive.stream\nxhlive.cam\nxhlive.org\nxhlive.stream\nxhupcewu.in\nxing.com\nxintaicz.cn\n"
  "xiti.com\nxlink3.com\nxlivesex.com\nxlivrdr.com\nxn--pckua2a7gp15o89zb.com\nxpln.tech\nxplosion.de\nxtremepush.com\n"
  "ya.ru\nyadro.ru\nyads.tech\nyagro29.farm\nyahoo.co.jp\nyahoo.com\nyandex.com\nyandex.md\n"
  "yandex.net\nyandex.ru\nyango.com\nycyd123.com\nyektanet.com\nyellow.ai\nyellowblue.io\nyeuketqua.net\n"
  "yext-pixel.com\nyext.com\nyextevents.com\nyieldlab.net\nyieldlove-ad-serving.net\nyieldmo.com\nyieldoptimizer.com\nymmobi.com\n"
  "yobi.ai\nyomedia.vn\nyotpoapi.com\nyottaa-network.net\nyottaa-prod.com\nyougreencolumn.com\nyouvisit.com\nyrxtam.com\n"
  "yumpu.com\nyunaq.com\nzaius.com\nzalo.me\nzapier.app\nzdbb.net\nzemanta.com\nzenimpact.io\n"
  "zentotem.net\nzeotap.com\nzergnet.com\nzero.kz\nzerodayromance.com\nzeropartyforms.com\nzeststack.com\nzetacx.net\n"
  "zg-api.com\nzijieapi.com\nzineone.com\nzip.co\nzipthelake.com\nzjptg.com\nzline0.com\nzlink0.com\n"
  "zlink7.com\nzlinkp.com\nzlinkt.com\nzmaticoo.com\nzoho.in\nzohopublic.ca\nzohopublic.in\nzohostratus.in\n"
  "zonos.com\nzoominfo.com\nzprk.io\nzucks.net\nzxyvrtd.com\n";

/* Injected at document start; also available to custom scripts.js. */
static const char *JS_HELPERS =
  "(function(){"
  "window.quietRead=function(){"
  "var s=document.getElementById('quiet-read-style');"
  "if(s){s.remove();return false;}"
  "s=document.createElement('style');s.id='quiet-read-style';"
  "s.textContent='header,nav,footer,aside,.sidebar,#comments,[role=navigation]{display:none!important}'+"
  "'body{background:#fff;color:#111;font:17px/1.65 Georgia,serif;max-width:44em;margin:2em auto;padding:0 1em}'+"
  "'article,main,#content,[role=main]{max-width:none}img{max-width:100%}';"
  "(document.head||document.documentElement).appendChild(s);return true;};"
  "window.quietHide=function(){"
  "if(window.quietHideOn){window.quietHideOn=false;"
  "document.removeEventListener('click',window.quietHideClick,true);"
  "document.removeEventListener('mousemove',window.quietHideMove,true);"
  "var s=document.getElementById('quiet-hide-style');if(s)s.remove();return false;}"
  "window.quietHideOn=true;"
  "var st=document.createElement('style');st.id='quiet-hide-style';"
  "st.textContent='[data-quiet-hover]{outline:2px dashed #4a90e2!important;"
  "background:rgba(74,144,226,.08)!important}';"
  "(document.head||document.documentElement).appendChild(st);"
  "window.quietHideMove=function(e){var p=window.quietHover;if(p)p.removeAttribute('data-quiet-hover');"
  "window.quietHover=e.target;if(e.target&&e.target.setAttribute)e.target.setAttribute('data-quiet-hover','');};"
  "window.quietHideClick=function(e){e.preventDefault();e.stopPropagation();"
  "var el=e.target;if(el&&el.style&&el!==document.body)el.style.setProperty('display','none','important');"
  "window.quietHideOn=false;document.removeEventListener('click',window.quietHideClick,true);"
  "document.removeEventListener('mousemove',window.quietHideMove,true);"
  "var s=document.getElementById('quiet-hide-style');if(s)s.remove();return true;};"
  "document.addEventListener('mousemove',window.quietHideMove,true);"
  "document.addEventListener('click',window.quietHideClick,true);return true;};"
  "})();\n";

static void select_tab(App *app, Tab *tab);
static WebKitWebView *active_web(App *app);
static void apply_filter(App *app, gboolean on);
static void setup_blocker(App *app);
static void maybe_update_filters(App *app);
static void fetch_filters(App *app);
static void wire_downloads(App *app, WebKitWebView *web);

static char *cfg_path(const char *name) {
  return g_build_filename(g_get_user_config_dir(), "quiet", name, NULL);
}

static char *tsv_field(const char *s) {
  GString *out = g_string_new("");
  if (s) {
    for (const char *p = s; *p; p++)
      g_string_append_c(out, (*p == '\t' || *p == '\r' || *p == '\n') ? ' ' : *p);
  }
  return g_string_free(out, FALSE);
}

static void tsv_append(const char *name, const char *a, const char *b) {
  char *path = cfg_path(name);
  FILE *f = g_fopen(path, "a");
  if (f) {
    char *x = tsv_field(a), *y = tsv_field(b);
    fprintf(f, "%s\t%s\n", x, y);
    g_free(x);
    g_free(y);
    fclose(f);
  }
  g_free(path);
}

static gboolean cfg_bool(const char *v, gboolean def) {
  if (!v) return def;
  if (g_strcmp0(v, "0") == 0) return FALSE;
  if (g_strcmp0(v, "1") == 0) return TRUE;
  return def;
}

static const char *search_template(const char *v) {
  if (!v || g_strcmp0(v, "ddg") == 0 || g_strcmp0(v, "duckduckgo") == 0)
    return "https://duckduckgo.com/?q={q}";
  if (g_strcmp0(v, "google") == 0) return "https://www.google.com/search?q={q}";
  if (g_strcmp0(v, "bing") == 0) return "https://www.bing.com/search?q={q}";
  if (g_strcmp0(v, "brave") == 0) return "https://search.brave.com/search?q={q}";
  return strstr(v, "{q}") ? v : "https://duckduckgo.com/?q={q}";
}

static const char *accent_color(const char *v) {
  if (g_strcmp0(v, "purple") == 0) return "#8b5cf6";
  if (g_strcmp0(v, "green") == 0) return "#16a34a";
  if (g_strcmp0(v, "orange") == 0) return "#f97316";
  if (g_strcmp0(v, "pink") == 0) return "#ec4899";
  return "#3468ff";
}

static void apply_theme(App *app) {
  gboolean dark = g_strcmp0(app->settings.theme, "light") != 0;
  g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", dark, NULL);
  const char *accent = accent_color(app->settings.accent);
  if (app->css) {
    gtk_style_context_remove_provider_for_display(
      gdk_display_get_default(), GTK_STYLE_PROVIDER(app->css));
    g_object_unref(app->css);
  }
  app->css = gtk_css_provider_new();
  char *css = g_strdup_printf(
    "window { background-color: %s; }"
    "entry:focus { border-color: %s; }"
    "list > row:selected { background-color: %s; color: #fff; border-radius: %dpx; }"
    ".welcome-title { font-size: 18px; font-weight: 700; color: %s; }"
    ".welcome { font-size: 13px; }"
    ".compact headerbar { min-height: 38px; padding: 2px 6px; }"
    ".compact list > row { padding: 4px 8px; margin: 1px 6px; border-radius: %dpx; }",
    dark ? "#15171c" : "#f7f8fa", accent, accent,
    app->settings.corners, accent, app->settings.corners);
  gtk_css_provider_load_from_string(app->css, css);
  gtk_style_context_add_provider_for_display(
    gdk_display_get_default(), GTK_STYLE_PROVIDER(app->css),
    GTK_STYLE_PROVIDER_PRIORITY_USER);
  g_free(css);
  if (app->window) {
    if (app->settings.compact) gtk_widget_add_css_class(app->window, "compact");
    else gtk_widget_remove_css_class(app->window, "compact");
  }
}

static void apply_sidebar(App *app) {
  if (!app->paned || !app->tab_scroll || !app->stack) return;
  gboolean right = g_strcmp0(app->settings.sidebar, "right") == 0;
  GtkWidget *want_start = right ? app->stack : app->tab_scroll;
  if (gtk_paned_get_start_child(GTK_PANED(app->paned)) != want_start) {
    g_object_ref(app->tab_scroll);
    g_object_ref(app->stack);
    gtk_widget_unparent(app->tab_scroll);
    gtk_widget_unparent(app->stack);
    GtkWidget *fresh = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_paned_set_start_child(GTK_PANED(fresh), want_start);
    gtk_paned_set_end_child(GTK_PANED(fresh),
                            right ? app->tab_scroll : app->stack);
    gtk_widget_set_hexpand(app->stack, TRUE);
    gtk_window_set_child(GTK_WINDOW(app->window), fresh);
    g_object_unref(app->tab_scroll);
    g_object_unref(app->stack);
    app->paned = fresh;
  }
  int width = MAX(400, gtk_widget_get_width(app->paned));
  int tabs = CLAMP(app->settings.sidebar_width, 120, 360);
  gtk_paned_set_position(GTK_PANED(app->paned), right ? width - tabs : tabs);
}

/* Search bangs: !w query. Built-ins first, bangs.tsv can override them. */
static const char *BUILTIN_BANGS[][2] = {
  {"w", "https://en.wikipedia.org/w/index.php?search={q}"},
  {"yt", "https://www.youtube.com/results?search_query={q}"},
  {"g", "https://www.google.com/search?q={q}"},
  {"ddg", "https://duckduckgo.com/?q={q}"},
  {"gh", "https://github.com/search?q={q}"},
  {"r", "https://www.reddit.com/search?q={q}"},
  {"a", "https://www.amazon.com/s?k={q}"},
  {"imdb", "https://www.imdb.com/find?q={q}"},
  {"maps", "https://www.google.com/maps/search/{q}"},
  {"tr", "https://translate.google.com/?text={q}"},
};

static void bangs_load(App *app) {
  app->bangs = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  for (guint i = 0; i < G_N_ELEMENTS(BUILTIN_BANGS); i++)
    g_hash_table_insert(app->bangs, g_strdup(BUILTIN_BANGS[i][0]),
                        g_strdup(BUILTIN_BANGS[i][1]));
  char *path = cfg_path("bangs.tsv"), *text = NULL;
  if (g_file_get_contents(path, &text, NULL, NULL)) {
    char **lines = g_strsplit(text, "\n", -1);
    for (char **p = lines; *p && **p; p++) {
      char **kv = g_strsplit(*p, "\t", 2);
      if (kv[0] && *kv[0] && kv[1] && *kv[1] && strchr(kv[1], '{'))
        g_hash_table_insert(app->bangs, g_strdup(kv[0]), g_strdup(kv[1]));
      g_strfreev(kv);
    }
    g_strfreev(lines);
    g_free(text);
  }
  g_free(path);
}

static void settings_load(App *app) {
  app->settings = (Settings){g_strdup("ddg"), g_strdup("about:blank"),
                             g_strdup("dark"), g_strdup("blue"),
                             g_strdup("left"), 180, 10,
                             TRUE, TRUE, TRUE, TRUE, TRUE, FALSE, TRUE};
  char *path = cfg_path("quiet.cfg"), *text = NULL;
  if (g_file_get_contents(path, &text, NULL, NULL)) {
    char **lines = g_strsplit(text, "\n", -1);
    for (char **p = lines; *p; p++) {
      char *line = g_strstrip(*p);
      if (!*line || *line == '#') continue;
      char **kv = g_strsplit(line, "=", 2);
      if (kv[0] && kv[1]) {
        char *key = g_strstrip(kv[0]), *val = g_strstrip(kv[1]);
        if (g_strcmp0(key, "search") == 0 &&
            (g_strcmp0(val, "ddg") == 0 || g_strcmp0(val, "duckduckgo") == 0 ||
             g_strcmp0(val, "google") == 0 || g_strcmp0(val, "bing") == 0 ||
             g_strcmp0(val, "brave") == 0 || strstr(val, "{q}"))) {
          g_free(app->settings.search);
          app->settings.search = g_strdup(val);
        } else if (g_strcmp0(key, "home") == 0 && *val) {
          g_free(app->settings.home);
          app->settings.home = tsv_field(val);
        } else if (g_strcmp0(key, "theme") == 0 &&
                   (g_strcmp0(val, "dark") == 0 || g_strcmp0(val, "light") == 0)) {
          g_free(app->settings.theme);
          app->settings.theme = g_strdup(val);
        } else if (g_strcmp0(key, "accent") == 0 &&
                   (g_strcmp0(val, "blue") == 0 || g_strcmp0(val, "purple") == 0 ||
                    g_strcmp0(val, "green") == 0 || g_strcmp0(val, "orange") == 0 ||
                    g_strcmp0(val, "pink") == 0)) {
          g_free(app->settings.accent);
          app->settings.accent = g_strdup(val);
        } else if (g_strcmp0(key, "sidebar") == 0 &&
                   (g_strcmp0(val, "left") == 0 || g_strcmp0(val, "right") == 0)) {
          g_free(app->settings.sidebar);
          app->settings.sidebar = g_strdup(val);
        } else if (g_strcmp0(key, "sidebarwidth") == 0) {
          int n = (int)g_ascii_strtoll(val, NULL, 10);
          if (n >= 120 && n <= 360) app->settings.sidebar_width = n;
        } else if (g_strcmp0(key, "corners") == 0) {
          int n = (int)g_ascii_strtoll(val, NULL, 10);
          if (n >= 0 && n <= 24) app->settings.corners = n;
        } else if (g_strcmp0(key, "compact") == 0)
          app->settings.compact = cfg_bool(val, app->settings.compact);
        else if (g_strcmp0(key, "block") == 0)
          app->settings.block = cfg_bool(val, app->settings.block);
        else if (g_strcmp0(key, "httpsfirst") == 0)
          app->settings.httpsfirst = cfg_bool(val, app->settings.httpsfirst);
        else if (g_strcmp0(key, "crosssite") == 0)
          app->settings.crosssite = cfg_bool(val, app->settings.crosssite);
        else if (g_strcmp0(key, "restore") == 0)
          app->settings.restore = cfg_bool(val, app->settings.restore);
        else if (g_strcmp0(key, "updatefilters") == 0)
          app->settings.updatefilters = cfg_bool(val, app->settings.updatefilters);
        else if (g_strcmp0(key, "intro") == 0)
          app->settings.intro_done = cfg_bool(val, FALSE);
      }
      g_strfreev(kv);
    }
    g_strfreev(lines);
    g_free(text);
  }
  g_free(path);
}

static void settings_save(App *app) {
  char *path = cfg_path("quiet.cfg");
  FILE *f = g_fopen(path, "w");
  if (f) {
    char *search = tsv_field(app->settings.search);
    char *home = tsv_field(app->settings.home);
    char *theme = tsv_field(app->settings.theme);
    char *accent = tsv_field(app->settings.accent);
    char *sidebar = tsv_field(app->settings.sidebar);
    fprintf(f, "search=%s\nhome=%s\ntheme=%s\naccent=%s\n"
                "sidebar=%s\nsidebarwidth=%d\ncorners=%d\ncompact=%d\n"
                "block=%d\nhttpsfirst=%d\ncrosssite=%d\nrestore=%d\n"
                "updatefilters=%d\nintro=%d\n",
            search, home, theme, accent, sidebar,
            app->settings.sidebar_width, app->settings.corners,
            app->settings.compact,
            app->settings.block, app->settings.httpsfirst,
            app->settings.crosssite, app->settings.restore,
            app->settings.updatefilters, app->settings.intro_done);
    g_free(search);
    g_free(home);
    g_free(theme);
    g_free(accent);
    g_free(sidebar);
    fclose(f);
  }
  g_free(path);
}

static void set_status(App *app, const char *msg) {
  gtk_label_set_text(GTK_LABEL(app->status), msg ? msg : "");
}

/* Turn what was typed into a URL, a bang search, a search, or a bare domain. */
static char *address_to_uri(App *app, const char *text) {
  while (*text == ' ') text++;
  if (!*text) return NULL;
  if (strstr(text, "://") || g_str_has_prefix(text, "about:")) return g_strdup(text);
  if (*text == '!') {
    const char *sp = strchr(text, ' ');
    if (sp) {
      char *key = g_strndup(text + 1, sp - text - 1);
      const char *tmpl = g_hash_table_lookup(app->bangs, key);
      g_free(key);
      if (tmpl) {
        char *escaped = g_uri_escape_string(sp + 1, NULL, TRUE);
        char **parts = g_strsplit(tmpl, "{q}", -1);
        char *uri = g_strjoinv(escaped, parts);
        g_strfreev(parts);
        g_free(escaped);
        return uri;
      }
    }
  }
  gboolean local = g_str_has_prefix(text, "localhost") &&
                   (text[9] == '\0' || text[9] == ':' || text[9] == '/');
  if (!strchr(text, ' ') && (strchr(text, '.') || local))
    return g_strconcat(app->settings.httpsfirst ? "https://" : "http://", text, NULL);
  char *escaped = g_uri_escape_string(text, NULL, TRUE);
  char **parts = g_strsplit(search_template(app->settings.search), "{q}", -1);
  char *uri = g_strjoinv(escaped, parts);
  g_strfreev(parts);
  g_free(escaped);
  return uri;
}

/* --- blocker: plain host rules + optional uBO-style custom rules --------- */

static char *json_escape(const char *s) {
  GString *out = g_string_new("");
  if (s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
      if (*p == '"' || *p == '\\') g_string_append_c(out, '\\');
      if (*p < 0x20) g_string_append_c(out, ' ');
      else g_string_append_c(out, (char)*p);
    }
  }
  return g_string_free(out, FALSE);
}

static char *pattern_regex(const char *p, gboolean separator) {
  GString *out = g_string_new("");
  for (; *p; p++) {
    if (*p == '*') g_string_append(out, ".*");
    else if (strchr(".+?()[]{}|^$\\/", *p)) {
      g_string_append_c(out, '\\');
      g_string_append_c(out, *p);
    } else g_string_append_c(out, *p);
  }
  if (separator) g_string_append(out, "(?:[/:?#]|$)");
  return g_string_free(out, FALSE);
}

static void rule_regex(GString *json, const char *rx, const char *extra,
                       gboolean except, const char *selector) {
  char *esc = json_escape(rx);
  if (json->len > 1) g_string_append_c(json, ',');
  g_string_append_printf(json, "{\"trigger\":{\"url-filter\":\"%s\"%s},\"action\":",
                         esc, extra ? extra : "");
  if (except) g_string_append(json, "{\"type\":\"ignore-previous-rules\"}");
  else if (selector) {
    char *sel = json_escape(selector);
    g_string_append_printf(json, "{\"type\":\"css-display-none\",\"selector\":\"%s\"}", sel);
    g_free(sel);
  } else g_string_append(json, "{\"type\":\"block\"}");
  g_string_append(json, "}");
  g_free(esc);
}

static void host_rule(GString *json, const char *host, gboolean except) {
  char *rx_host = pattern_regex(host, FALSE);
  char *exact_http = g_strconcat("^http://", rx_host, "/", NULL);
  char *exact_https = g_strconcat("^https://", rx_host, "/", NULL);
  char *sub_http = g_strconcat("^http://[^/]*\\.", rx_host, "/", NULL);
  char *sub_https = g_strconcat("^https://[^/]*\\.", rx_host, "/", NULL);
  rule_regex(json, exact_http, NULL, except, NULL);
  rule_regex(json, exact_https, NULL, except, NULL);
  rule_regex(json, sub_http, NULL, except, NULL);
  rule_regex(json, sub_https, NULL, except, NULL);
  g_free(exact_http);
  g_free(exact_https);
  g_free(sub_http);
  g_free(sub_https);
  g_free(rx_host);
}

/* uBO/Privacy Badger style lines still work in rules.txt; plain hosts are
 * the generated format. */
static void blocker_line(GString *json, const char *line) {
  char *copy = g_strstrip(g_strdup(line));
  if (!*copy || *copy == '!' || (*copy == '#' && copy[1] != '#')) {
    g_free(copy);
    return;
  }
  gboolean except = FALSE;
  if (g_str_has_prefix(copy, "@@")) { except = TRUE; memmove(copy, copy + 2, strlen(copy) - 1); }
  copy = g_strstrip(copy);
  if (!strstr(copy, "||") && !strstr(copy, "##") && !strchr(copy, '$')) {
    host_rule(json, copy, except);
    g_free(copy);
    return;
  }

  char *cos = strstr(copy, "##");
  if (cos && cos[2] != '@') {
    char *hosts = g_strndup(copy, cos - copy);
    const char *selector = g_strstrip(cos + 2);
    if (*selector) {
      char **list = g_strsplit(hosts, ",", -1);
      for (char **h = list; *h; h++) {
        char *host = g_strstrip(*h);
        if (*host) {
          char *rx = g_strcmp0(host, "*") == 0 ? g_strdup(".*") : pattern_regex(host, FALSE);
          rule_regex(json, rx, NULL, except, selector);
          g_free(rx);
        }
      }
      g_strfreev(list);
    }
    g_free(hosts);
  } else if (!cos) {
    char *dollar = strchr(copy, '$'), *opts = NULL;
    if (dollar) { opts = g_strdup(dollar + 1); *dollar = '\0'; }
    char *pat = g_strstrip(copy);
    gboolean sep = g_str_has_suffix(pat, "^");
    if (sep) pat[strlen(pat) - 1] = '\0';
    if (g_str_has_prefix(pat, "||")) pat += 2;
    else if (*pat == '|') pat++;
    pat = g_strstrip(pat);
    if (*pat) {
      char *type = NULL;
      if (opts && strstr(opts, "script")) type = g_strdup(",\"resource-type\":[\"script\"]");
      else if (opts && strstr(opts, "image")) type = g_strdup(",\"resource-type\":[\"image\"]");
      else if (opts && strstr(opts, "xmlhttprequest")) type = g_strdup(",\"resource-type\":[\"fetch\"]");
      char *rx = pattern_regex(pat, sep);
      rule_regex(json, rx, type, except, NULL);
      g_free(rx);
      g_free(type);
    }
    g_free(opts);
  }
  g_free(copy);
}

static char *blocker_json(void) {
  GString *json = g_string_new("[");
  char *path = cfg_path("filters.txt"), *text = NULL;
  if (!g_file_get_contents(path, &text, NULL, NULL)) text = g_strdup(FALLBACK_HOSTS);
  g_free(path);
  char **lines = g_strsplit(text, "\n", -1);
  for (char **p = lines; *p; p++) blocker_line(json, *p);
  g_strfreev(lines);
  g_free(text);

  path = cfg_path("rules.txt");
  text = NULL;
  if (g_file_get_contents(path, &text, NULL, NULL)) {
    lines = g_strsplit(text, "\n", -1);
    for (char **p = lines; *p; p++) blocker_line(json, *p);
    g_strfreev(lines);
    g_free(text);
  }
  g_free(path);

  /* allow.tsv entries go last: ignore-previous-rules overrides blocks */
  path = cfg_path("allow.tsv");
  text = NULL;
  if (g_file_get_contents(path, &text, NULL, NULL)) {
    lines = g_strsplit(text, "\n", -1);
    for (char **p = lines; *p && **p; p++) {
      char **kv = g_strsplit(*p, "\t", 2);
      if (!kv[0]) { g_strfreev(kv); continue; } /* g_strsplit("") is empty */
      char *host = g_strstrip(kv[0]);
      char *prefix = kv[1] ? g_strstrip(kv[1]) : (char *)"";
      if (*host) {
        char *line = g_strdup_printf("@@||%s%s^", host, prefix);
        blocker_line(json, line);
        g_free(line);
      }
      g_strfreev(kv);
    }
    g_strfreev(lines);
    g_free(text);
  }
  g_free(path);
  g_string_append_c(json, ']');
  return g_string_free(json, FALSE);
}

static void apply_filter(App *app, gboolean on) {
  for (guint i = 0; i < app->tabs->len; i++) {
    Tab *tab = g_ptr_array_index(app->tabs, i);
    WebKitUserContentManager *m = webkit_web_view_get_user_content_manager(tab->web);
    if (on && app->filter) webkit_user_content_manager_add_filter(m, app->filter);
    else webkit_user_content_manager_remove_all_filters(m);
    if (tab->side) {
      m = webkit_web_view_get_user_content_manager(tab->side);
      if (on && app->filter) webkit_user_content_manager_add_filter(m, app->filter);
      else webkit_user_content_manager_remove_all_filters(m);
    }
  }
}

static void filter_loaded(GObject *src, GAsyncResult *res, gpointer data) {
  App *app = data;
  GError *err = NULL;
  WebKitUserContentFilter *f = webkit_user_content_filter_store_load_finish(
    WEBKIT_USER_CONTENT_FILTER_STORE(src), res, &err);
  if (err) {
    g_printerr("quiet: filter load: %s\n", err->message);
    g_error_free(err);
  } else {
    if (app->filter) webkit_user_content_filter_unref(app->filter);
    app->filter = f;
    apply_filter(app, app->settings.block);
  }
  g_object_unref(src);
}

static void filter_saved(GObject *src, GAsyncResult *res, gpointer data) {
  App *app = data;
  WebKitUserContentFilterStore *store = WEBKIT_USER_CONTENT_FILTER_STORE(src);
  GError *err = NULL;
  WebKitUserContentFilter *f = webkit_user_content_filter_store_save_finish(store, res, &err);
  if (err) {
    g_printerr("quiet: filter save: %s\n", err->message);
    g_error_free(err);
    g_object_unref(src);
    return;
  }
  if (f) webkit_user_content_filter_unref(f);
  webkit_user_content_filter_store_load(store, "quiet-block", NULL, filter_loaded, app);
}

static void setup_blocker(App *app) {
  char *dir = g_build_filename(app->dir, "filters", NULL);
  g_mkdir_with_parents(dir, 0700);
  WebKitUserContentFilterStore *store = webkit_user_content_filter_store_new(dir);
  g_free(dir);
  char *json = blocker_json();
  GBytes *bytes = g_bytes_new_take(json, strlen(json));
  webkit_user_content_filter_store_save(store, "quiet-block", bytes, NULL, filter_saved, app);
  g_bytes_unref(bytes);
}

static void setup_scripts(App *app) {
  GString *source = g_string_new(JS_HELPERS);
  char *path = cfg_path("scripts.js"), *text = NULL;
  if (g_file_get_contents(path, &text, NULL, NULL)) {
    g_string_append(source, text);
    g_free(text);
  }
  g_free(path);
  app->script = webkit_user_script_new(source->str, WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
                                       WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
  g_string_free(source, TRUE);
}

/* --- verified filter list update (WebKit download, SHA-256, 1 MB cap) ---- */

static char *manifest_sha(const char *text) {
  const char *p = strstr(text, "\"sha256\"");
  if (!p || !(p = strchr(p, ':')) || !(p = strchr(p, '"'))) return NULL;
  char *sha = g_strdup(++p);
  char *end = strchr(sha, '"');
  if (end) *end = '\0';
  else { g_free(sha); sha = NULL; }
  return sha && strlen(sha) == 64 ? sha : (g_free(sha), NULL);
}

static void update_done(App *app, const char *msg) {
  app->fetching = FALSE;
  set_status(app, msg);
}

static void accept_filters(App *app) {
  char *tmp = g_build_filename(app->dir, ".filters.tmp", NULL);
  char *text = NULL;
  gsize len = 0;
  if (!g_file_get_contents(tmp, &text, &len, NULL) || len > MAX_FILTER_BYTES || !app->filter_sha) {
    g_free(text);
    g_free(tmp);
    update_done(app, "Filter update failed; using local rules");
    return;
  }
  char *sum = g_compute_checksum_for_data(G_CHECKSUM_SHA256, (const guchar *)text, len);
  if (!sum || g_ascii_strcasecmp(sum, app->filter_sha) != 0) {
    g_printerr("quiet: filter checksum mismatch\n");
    g_free(sum);
    g_free(text);
    g_free(tmp);
    update_done(app, "Filter checksum mismatch; using local rules");
    return;
  }
  g_free(sum);
  char *cache = cfg_path("filters.txt");
  g_file_set_contents(cache, text, len, NULL);
  g_free(cache);
  g_free(text);
  g_unlink(tmp);
  g_free(tmp);
  setup_blocker(app);
  update_done(app, "Filter list updated");
}

static void accept_manifest(App *app) {
  char *tmp = g_build_filename(app->dir, ".manifest.tmp", NULL);
  char *text = NULL;
  gsize len = 0;
  gboolean ok = g_file_get_contents(tmp, &text, &len, NULL) && len <= MAX_FILTER_BYTES;
  g_unlink(tmp);
  g_free(tmp);
  char *sha = ok ? manifest_sha(text) : NULL;
  g_free(text);
  if (!sha) {
    update_done(app, "Filter manifest failed; using local rules");
    return;
  }
  g_free(app->filter_sha);
  app->filter_sha = sha;
  set_status(app, "Checking filter list...");
  webkit_network_session_download_uri(webkit_network_session_get_default(), FILTERS_URL);
}

static void maybe_update_filters(App *app) {
  if (!app->settings.updatefilters || app->fetching) return;
  char *marker = cfg_path("filters.checked");
  GStatBuf st;
  gboolean due = g_stat(marker, &st) != 0 ||
                 g_get_real_time() / G_TIME_SPAN_SECOND - st.st_mtime >= 24 * 3600;
  g_free(marker);
  if (due) fetch_filters(app);
}

static void fetch_filters(App *app) {
  if (app->fetching) return;
  app->fetching = TRUE;
  char *marker = cfg_path("filters.checked");
  g_file_set_contents(marker, "", 0, NULL);
  g_free(marker);
  set_status(app, "Checking filter list...");
  webkit_network_session_download_uri(webkit_network_session_get_default(), MANIFEST_URL);
}

/* --- web views, tabs, navigation ---------------------------------------- */

static void on_title_changed(GObject *obj, GParamSpec *pspec, gpointer data) {
  (void)pspec;
  Tab *tab = data;
  if (WEBKIT_WEB_VIEW(obj) != tab->web) return;
  const char *title = webkit_web_view_get_title(WEBKIT_WEB_VIEW(obj));
  gtk_label_set_text(GTK_LABEL(tab->label), (title && *title) ? title : "New tab");
}

static void on_uri_changed(GObject *obj, GParamSpec *pspec, gpointer data) {
  (void)pspec;
  Tab *tab = data;
  if (WEBKIT_WEB_VIEW(obj) != active_web(tab->app)) return;
  const char *uri = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(obj));
  gtk_editable_set_text(GTK_EDITABLE(tab->app->entry), uri ? uri : "");
}

static void on_load_changed(WebKitWebView *web, WebKitLoadEvent event, gpointer data) {
  Tab *tab = data;
  if (event != WEBKIT_LOAD_FINISHED) return;
  g_free(tab->failed);
  tab->failed = NULL;
  const char *uri = webkit_web_view_get_uri(web);
  if (!uri || g_str_has_prefix(uri, "about:")) return;
  const char *title = webkit_web_view_get_title(web);
  tsv_append("history.tsv", title && *title ? title : uri, uri);
}

static gboolean on_load_failed(WebKitWebView *web, WebKitLoadEvent event,
                               const char *uri, GError *error, gpointer data) {
  (void)event; (void)error;
  Tab *tab = data;
  if (!tab->app->settings.httpsfirst || !uri || !g_str_has_prefix(uri, "https://")) return FALSE;
  char *http = g_strconcat("http://", uri + 8, NULL);
  if (g_strcmp0(tab->failed, http) == 0) { g_free(http); return FALSE; }
  g_free(tab->failed);
  tab->failed = g_strdup(http);
  webkit_web_view_load_uri(web, http);
  g_free(http);
  return TRUE;
}

static void on_web_click(GtkGestureClick *gesture, gint n, gdouble x, gdouble y, gpointer data) {
  (void)n; (void)x; (void)y;
  Tab *tab = data;
  GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
  tab->app->active_side = (tab->side && w == GTK_WIDGET(tab->side));
  const char *uri = webkit_web_view_get_uri(WEBKIT_WEB_VIEW(w));
  gtk_editable_set_text(GTK_EDITABLE(tab->app->entry), uri ? uri : "");
}

static WebKitWebView *web_new(App *app, Tab *tab) {
  WebKitWebView *web = WEBKIT_WEB_VIEW(webkit_web_view_new());
  g_signal_connect(web, "notify::title", G_CALLBACK(on_title_changed), tab);
  g_signal_connect(web, "notify::uri", G_CALLBACK(on_uri_changed), tab);
  g_signal_connect(web, "load-changed", G_CALLBACK(on_load_changed), tab);
  g_signal_connect(web, "load-failed", G_CALLBACK(on_load_failed), tab);
  GtkGesture *click = gtk_gesture_click_new();
  g_signal_connect(click, "released", G_CALLBACK(on_web_click), tab);
  gtk_widget_add_controller(GTK_WIDGET(web), GTK_EVENT_CONTROLLER(click));
  WebKitUserContentManager *m = webkit_web_view_get_user_content_manager(web);
  if (app->filter && app->settings.block) webkit_user_content_manager_add_filter(m, app->filter);
  if (app->script) webkit_user_content_manager_add_script(m, app->script);
  wire_downloads(app, web);
  return web;
}

static WebKitWebView *active_web(App *app) {
  if (!app || !app->current) return NULL;
  if (app->split && app->active_side && app->current->side) return app->current->side;
  return app->current->web;
}

static void ensure_side(App *app, Tab *tab) {
  if (tab->side) return;
  tab->side = web_new(app, tab);
  g_object_ref_sink(tab->side);
  gtk_paned_set_end_child(GTK_PANED(tab->paned), GTK_WIDGET(tab->side));
  const char *uri = webkit_web_view_get_uri(tab->web);
  webkit_web_view_load_uri(tab->side, uri && *uri ? uri : app->settings.home);
  app->active_side = TRUE;
}

static Tab *tab_new(App *app, const char *uri) {
  Tab *tab = g_new0(Tab, 1);
  tab->app = app;
  tab->id = app->next_id++;
  tab->stack_name = g_strdup_printf("tab-%d", tab->id);
  tab->paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
  tab->web = web_new(app, tab);
  gtk_paned_set_start_child(GTK_PANED(tab->paned), GTK_WIDGET(tab->web));
  gtk_stack_add_named(GTK_STACK(app->stack), tab->paned, tab->stack_name);

  tab->label = gtk_label_new("New tab");
  gtk_label_set_xalign(GTK_LABEL(tab->label), 0.0);
  gtk_label_set_ellipsize(GTK_LABEL(tab->label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_margin_start(tab->label, 8);
  gtk_widget_set_margin_end(tab->label, 8);
  gtk_widget_set_margin_top(tab->label, 6);
  gtk_widget_set_margin_bottom(tab->label, 6);
  tab->row = gtk_list_box_row_new();
  gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(tab->row), tab->label);
  gtk_list_box_append(GTK_LIST_BOX(app->list), tab->row);

  g_ptr_array_add(app->tabs, tab);
  select_tab(app, tab);
  webkit_web_view_load_uri(tab->web, uri && *uri ? uri : app->settings.home);
  return tab;
}

static void mru_touch(App *app, Tab *tab) {
  g_ptr_array_remove(app->mru, tab);
  g_ptr_array_insert(app->mru, 0, tab);
}

static void select_tab(App *app, Tab *tab) {
  mru_touch(app, tab);
  app->current = tab;
  app->active_side = FALSE;
  gtk_stack_set_visible_child_name(GTK_STACK(app->stack), tab->stack_name);
  gtk_list_box_select_row(GTK_LIST_BOX(app->list), GTK_LIST_BOX_ROW(tab->row));
  if (app->split) ensure_side(app, tab);
  if (tab->side) gtk_widget_set_visible(GTK_WIDGET(tab->side), app->split);
  const char *uri = webkit_web_view_get_uri(tab->web);
  gtk_editable_set_text(GTK_EDITABLE(app->entry), uri ? uri : "");
}

static void tab_close(App *app, Tab *tab) {
  const char *uri = webkit_web_view_get_uri(tab->web);
  if (uri && *uri && !g_str_has_prefix(uri, "about:")) {
    g_ptr_array_add(app->closed, g_strdup(uri));
    while (app->closed->len > 20)
      g_free(g_ptr_array_remove_index(app->closed, 0));
  }
  if (app->tabs->len <= 1) { /* always keep one tab open */
    webkit_web_view_load_uri(tab->web, app->settings.home);
    return;
  }
  guint index;
  if (!g_ptr_array_find(app->tabs, tab, &index)) return;
  g_ptr_array_remove(app->mru, tab);
  gtk_list_box_remove(GTK_LIST_BOX(app->list), tab->row);
  gtk_stack_remove(GTK_STACK(app->stack), tab->paned);
  g_ptr_array_remove_index(app->tabs, index);
  Tab *next = g_ptr_array_index(app->tabs, index < app->tabs->len ? index : index - 1);
  select_tab(app, next);
  g_object_unref(tab->side);
  g_free(tab->stack_name);
  g_free(tab->failed);
  g_free(tab);
}

static void reopen_tab(App *app) {
  if (!app->closed->len) { set_status(app, "No closed tabs"); return; }
  char *uri = g_ptr_array_index(app->closed, app->closed->len - 1);
  g_ptr_array_remove_index(app->closed, app->closed->len - 1);
  tab_new(app, uri);
  g_free(uri);
}

static void on_row_selected(GtkListBox *box, GtkListBoxRow *row, gpointer data) {
  (void)box;
  App *app = data;
  if (!row) return;
  for (guint i = 0; i < app->tabs->len; i++) {
    Tab *tab = g_ptr_array_index(app->tabs, i);
    if (tab->row == GTK_WIDGET(row) && tab != app->current) {
      select_tab(app, tab);
      return;
    }
  }
}

static void on_entry_activate(GtkEntry *entry, gpointer data) {
  App *app = data;
  char *uri = address_to_uri(app, gtk_editable_get_text(GTK_EDITABLE(entry)));
  WebKitWebView *web = active_web(app);
  if (uri && web) webkit_web_view_load_uri(web, uri);
  g_free(uri);
}

static void on_back(GtkButton *b, gpointer data) {
  (void)b;
  App *app = data;
  if (active_web(app)) webkit_web_view_go_back(active_web(app));
}

static void on_forward(GtkButton *b, gpointer data) {
  (void)b;
  App *app = data;
  if (active_web(app)) webkit_web_view_go_forward(active_web(app));
}

static void on_reload(GtkButton *b, gpointer data) {
  (void)b;
  App *app = data;
  if (active_web(app)) webkit_web_view_reload(active_web(app));
}

/* --- downloads ---------------------------------------------------------- */

static const char *download_uri(WebKitDownload *dl) {
  WebKitURIRequest *req = webkit_download_get_request(dl);
  return req ? webkit_uri_request_get_uri(req) : "";
}

static char *download_name(const char *uri, const char *suggested) {
  char *base = NULL;
  if (suggested && *suggested) base = g_path_get_basename(suggested);
  if (!base) {
    const char *cut = strchr(uri, '?');
    char *head = cut ? g_strndup(uri, cut - uri) : g_strdup(uri);
    char *path = g_path_get_basename(head);
    base = g_uri_unescape_string(path, NULL);
    g_free(path);
    g_free(head);
  }
  if (!base || !*base) { g_free(base); base = g_strdup("download"); }
  return base;
}

static void on_download_response(GObject *obj, GParamSpec *pspec, gpointer data) {
  (void)pspec;
  App *app = data;
  WebKitDownload *dl = WEBKIT_DOWNLOAD(obj);
  WebKitURIResponse *response = webkit_download_get_response(dl);
  if (!response) return;
  const char *uri = download_uri(dl);
  const char *suggested = webkit_uri_response_get_suggested_filename(response);
  char *dest;
  if (g_strcmp0(uri, MANIFEST_URL) == 0)
    dest = g_build_filename(app->dir, ".manifest.tmp", NULL);
  else if (g_strcmp0(uri, FILTERS_URL) == 0)
    dest = g_build_filename(app->dir, ".filters.tmp", NULL);
  else {
    const char *dir = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    if (!dir) dir = g_get_home_dir();
    g_mkdir_with_parents(dir, 0700);
    char *name = download_name(uri, suggested);
    dest = g_build_filename(dir, name, NULL);
    g_free(name);
  }
  webkit_download_set_destination(dl, dest);
  g_free(dest);
}

static void on_received_data(WebKitDownload *dl, guint64 length, gpointer data) {
  (void)data;
  const char *uri = download_uri(dl);
  if ((g_strcmp0(uri, MANIFEST_URL) == 0 || g_strcmp0(uri, FILTERS_URL) == 0) &&
      length > MAX_FILTER_BYTES)
    webkit_download_cancel(dl);
}

static void on_download_finished(WebKitDownload *dl, gpointer data) {
  App *app = data;
  const char *uri = download_uri(dl);
  if (g_strcmp0(uri, MANIFEST_URL) == 0) { accept_manifest(app); return; }
  if (g_strcmp0(uri, FILTERS_URL) == 0) { accept_filters(app); return; }
  const char *dest = webkit_download_get_destination(dl);
  tsv_append("downloads.tsv", dest ? dest : uri, uri);
  set_status(app, "Download finished");
}

static void on_download_failed(WebKitDownload *dl, GError *error, gpointer data) {
  (void)error;
  App *app = data;
  const char *uri = download_uri(dl);
  if (g_strcmp0(uri, MANIFEST_URL) == 0 || g_strcmp0(uri, FILTERS_URL) == 0)
    update_done(app, "Filter update failed; using local rules");
  else set_status(app, "Download failed");
}

static void download_started(WebKitNetworkSession *session, WebKitDownload *dl, gpointer data) {
  (void)session;
  App *app = data;
  g_signal_connect(dl, "notify::response", G_CALLBACK(on_download_response), app);
  g_signal_connect(dl, "received-data", G_CALLBACK(on_received_data), app);
  g_signal_connect(dl, "finished", G_CALLBACK(on_download_finished), app);
  g_signal_connect(dl, "failed", G_CALLBACK(on_download_failed), app);
  on_download_response(G_OBJECT(dl), NULL, app); /* in case response is already set */
}

static void wire_downloads(App *app, WebKitWebView *web) {
  (void)web;
  if (app->download_wired) return;
  app->download_wired = TRUE;
  g_signal_connect(webkit_network_session_get_default(), "download-started",
                   G_CALLBACK(download_started), app);
}

/* --- bookmarks, find, reading mode -------------------------------------- */

static void bookmark_toggle(App *app) {
  WebKitWebView *web = active_web(app);
  const char *uri = web ? webkit_web_view_get_uri(web) : NULL;
  if (!uri || !*uri) return;
  char *path = cfg_path("bookmarks.tsv"), *text = NULL;
  gboolean found = FALSE;
  if (g_file_get_contents(path, &text, NULL, NULL)) {
    char **lines = g_strsplit(text, "\n", -1);
    for (char **p = lines; *p; p++) {
      char **kv = g_strsplit(*p, "\t", 2);
      if (kv[1] && g_strcmp0(g_strstrip(kv[1]), uri) == 0) found = TRUE;
      g_strfreev(kv);
    }
    g_strfreev(lines);
    g_free(text);
  }
  g_free(path);
  if (found) {
    path = cfg_path("bookmarks.tsv");
    text = NULL;
    if (g_file_get_contents(path, &text, NULL, NULL)) {
      char **lines = g_strsplit(text, "\n", -1);
      FILE *f = g_fopen(path, "w");
      if (f) {
        for (char **p = lines; *p; p++) {
          char **kv = g_strsplit(*p, "\t", 2);
          gboolean match = kv[1] && g_strcmp0(g_strstrip(kv[1]), uri) == 0;
          g_strfreev(kv);
          if (!match && **p) fprintf(f, "%s\n", *p);
        }
        fclose(f);
      }
      g_strfreev(lines);
      g_free(text);
    }
    g_free(path);
    set_status(app, "Bookmark removed");
  } else {
    const char *title = webkit_web_view_get_title(web);
    tsv_append("bookmarks.tsv", title && *title ? title : uri, uri);
    set_status(app, "Bookmark added");
  }
}

static void run_js(App *app, const char *expression) {
  WebKitWebView *web = active_web(app);
  if (web) webkit_web_view_evaluate_javascript(web, expression, -1, NULL, NULL, NULL, NULL, NULL);
}

static void find_search(GtkSearchEntry *entry, gpointer data) {
  (void)entry;
  App *app = data;
  WebKitWebView *web = active_web(app);
  if (!web) return;
  webkit_find_controller_search(webkit_web_view_get_find_controller(web),
    gtk_editable_get_text(GTK_EDITABLE(app->find_entry)),
    WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE | WEBKIT_FIND_OPTIONS_WRAP_AROUND, 1000);
}

static void find_step(GtkButton *b, gpointer data) {
  App *app = data;
  WebKitWebView *web = active_web(app);
  if (!web) return;
  WebKitFindController *find = webkit_web_view_get_find_controller(web);
  if (g_strcmp0(gtk_button_get_icon_name(b), "go-previous-symbolic") == 0)
    webkit_find_controller_search_previous(find);
  else webkit_find_controller_search_next(find);
}

static void find_activate(GtkEntry *entry, gpointer data) {
  (void)entry;
  App *app = data;
  WebKitWebView *web = active_web(app);
  if (web) webkit_find_controller_search_next(webkit_web_view_get_find_controller(web));
}

static void find_close(App *app) {
  WebKitWebView *web = active_web(app);
  if (web) webkit_find_controller_search_finish(webkit_web_view_get_find_controller(web));
  gtk_widget_set_visible(app->find_box, FALSE);
}

/* --- native list dialogs for history, bookmarks and downloads ----------- */

typedef struct {
  App *app;
  GtkWidget *win, *list;
  char *file;
  gboolean is_download;
} ListUi;

static void list_fill(ListUi *ui) {
  GtkListBox *list = GTK_LIST_BOX(ui->list);
  GtkListBoxRow *row;
  while ((row = gtk_list_box_get_row_at_index(list, 0)))
    gtk_list_box_remove(list, GTK_WIDGET(row));
  char *text = NULL;
  if (!g_file_get_contents(ui->file, &text, NULL, NULL)) return;
  char **lines = g_strsplit(text, "\n", -1);
  for (char **p = lines; *p && **p; p++) {
    char **kv = g_strsplit(*p, "\t", 2);
    const char *a = kv[0] ? kv[0] : "";
    const char *b = kv[1] ? kv[1] : a;
    char *label = g_strdup_printf("%s  -  %s", a, b);
    GtkWidget *lab = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(lab), 0.0);
    gtk_label_set_ellipsize(GTK_LABEL(lab), PANGO_ELLIPSIZE_END);
    gtk_widget_set_margin_start(lab, 8);
    gtk_widget_set_margin_end(lab, 8);
    gtk_widget_set_margin_top(lab, 5);
    gtk_widget_set_margin_bottom(lab, 5);
    row = GTK_LIST_BOX_ROW(gtk_list_box_row_new());
    gtk_list_box_row_set_child(row, lab);
    g_object_set_data_full(G_OBJECT(row), "value", g_strdup(b), g_free);
    g_object_set_data_full(G_OBJECT(row), "line", g_strdup(*p), g_free);
    gtk_list_box_append(list, GTK_WIDGET(row));
    g_free(label);
    g_strfreev(kv);
  }
  g_strfreev(lines);
  g_free(text);
}

static void list_activate(GtkListBox *box, GtkListBoxRow *row, gpointer data) {
  (void)box;
  ListUi *ui = data;
  const char *value = g_object_get_data(G_OBJECT(row), "value");
  if (!value || !*value) return;
  if (ui->is_download) {
    GFile *file = g_file_new_for_path(value);
    char *uri = g_file_get_uri(file);
    g_app_info_launch_default_for_uri(uri, NULL, NULL);
    g_free(uri);
    g_object_unref(file);
  } else {
    WebKitWebView *web = active_web(ui->app);
    if (web) webkit_web_view_load_uri(web, value);
    gtk_window_destroy(GTK_WINDOW(ui->win));
  }
}

static void list_remove(GtkButton *b, gpointer data) {
  (void)b;
  ListUi *ui = data;
  GtkListBoxRow *row = gtk_list_box_get_selected_row(GTK_LIST_BOX(ui->list));
  if (!row) return;
  const char *line = g_object_get_data(G_OBJECT(row), "line");
  char *text = NULL;
  if (g_file_get_contents(ui->file, &text, NULL, NULL)) {
    char **lines = g_strsplit(text, "\n", -1);
    FILE *f = g_fopen(ui->file, "w");
    if (f) {
      for (char **p = lines; *p; p++)
        if (**p && g_strcmp0(*p, line) != 0) fprintf(f, "%s\n", *p);
      fclose(f);
    }
    g_strfreev(lines);
    g_free(text);
  }
  list_fill(ui);
}

static void list_destroy(GtkWindow *win, gpointer data) {
  (void)win;
  ListUi *ui = data;
  g_free(ui->file);
  g_free(ui);
}

static void list_dialog(App *app, const char *title, const char *name, gboolean is_download) {
  ListUi *ui = g_new0(ListUi, 1);
  ui->app = app;
  ui->file = cfg_path(name);
  ui->is_download = is_download;
  ui->win = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(ui->win), title);
  gtk_window_set_transient_for(GTK_WINDOW(ui->win), GTK_WINDOW(app->window));
  gtk_window_set_default_size(GTK_WINDOW(ui->win), 700, 450);
  g_signal_connect(ui->win, "destroy", G_CALLBACK(list_destroy), ui);

  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_margin_start(box, 8);
  gtk_widget_set_margin_end(box, 8);
  gtk_widget_set_margin_top(box, 8);
  gtk_widget_set_margin_bottom(box, 8);
  ui->list = gtk_list_box_new();
  gtk_list_box_set_selection_mode(GTK_LIST_BOX(ui->list), GTK_SELECTION_SINGLE);
  g_signal_connect(ui->list, "row-activated", G_CALLBACK(list_activate), ui);
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), ui->list);
  gtk_widget_set_vexpand(scroll, TRUE);
  gtk_box_append(GTK_BOX(box), scroll);

  GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *remove = gtk_button_new_with_label("Remove");
  GtkWidget *close = gtk_button_new_with_label("Close");
  g_signal_connect(remove, "clicked", G_CALLBACK(list_remove), ui);
  g_signal_connect_swapped(close, "clicked", G_CALLBACK(gtk_window_destroy), ui->win);
  gtk_box_append(GTK_BOX(buttons), remove);
  gtk_box_append(GTK_BOX(buttons), close);
  gtk_box_append(GTK_BOX(box), buttons);
  gtk_window_set_child(GTK_WINDOW(ui->win), box);
  list_fill(ui);
  gtk_window_present(GTK_WINDOW(ui->win));
}

/* --- settings dialog ----------------------------------------------------- */

static const char *INTRO_TEXT =
  "Welcome to Quiet. Pick a few defaults; change them later with Ctrl+,.\n"
  "Shortcuts: Ctrl+T new tab, Ctrl+W close tab, Ctrl+Shift+T reopen tab, "
  "Ctrl+L or Alt+D address, Ctrl+R or F5 reload, Alt+Left/Right back and "
  "forward, Ctrl+F find, Ctrl+D bookmark, Ctrl+H history, Ctrl+Shift+B "
  "bookmarks, Ctrl+J downloads, Ctrl+Shift+R reading mode, Ctrl+Shift+H "
  "hide element, Ctrl+Shift+S split view, Ctrl+Tab recent tab, Ctrl+Shift+C "
  "copy URL, Ctrl+Shift+V paste and go, Ctrl+, settings.\n"
  "Search shortcuts: !w Wikipedia, !yt YouTube, !gh GitHub. Add your own in bangs.tsv.";

typedef struct {
  App *app;
  GtkWidget *win, *provider, *custom, *home, *theme, *accent, *sidebar;
  GtkWidget *sidebar_width, *corners, *compact;
  GtkWidget *block, *httpsfirst, *crosssite, *restore, *updatefilters;
} SettingsUi;

static const char *PROVIDERS[] = {"ddg", "google", "bing", "brave", "custom"};
static const char *ACCENTS[] = {"blue", "purple", "green", "orange", "pink"};

static void settings_ui_free(GtkWindow *win, gpointer data) {
  (void)win;
  g_free(data);
}

static void settings_apply(SettingsUi *ui) {
  App *app = ui->app;
  guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->provider));
  const char *value = idx < 4 ? PROVIDERS[idx]
    : gtk_editable_get_text(GTK_EDITABLE(ui->custom));
  if (!strstr(search_template(value), "{q}")) value = "ddg";
  g_free(app->settings.search);
  app->settings.search = g_strdup(value);
  g_free(app->settings.home);
  const char *home = gtk_editable_get_text(GTK_EDITABLE(ui->home));
  app->settings.home = tsv_field(*home ? home : "about:blank");
  guint theme = gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->theme));
  guint accent = gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->accent));
  g_free(app->settings.theme);
  g_free(app->settings.accent);
  app->settings.theme = g_strdup(theme == 0 ? "dark" : "light");
  app->settings.accent = g_strdup(ACCENTS[accent < G_N_ELEMENTS(ACCENTS) ? accent : 0]);
  guint side = gtk_drop_down_get_selected(GTK_DROP_DOWN(ui->sidebar));
  g_free(app->settings.sidebar);
  app->settings.sidebar = g_strdup(side == 1 ? "right" : "left");
  app->settings.sidebar_width = (int)gtk_spin_button_get_value(GTK_SPIN_BUTTON(ui->sidebar_width));
  app->settings.corners = (int)gtk_spin_button_get_value(GTK_SPIN_BUTTON(ui->corners));
  app->settings.compact = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->compact));
  app->settings.block = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->block));
  app->settings.httpsfirst = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->httpsfirst));
  app->settings.crosssite = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->crosssite));
  app->settings.restore = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->restore));
  app->settings.updatefilters = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->updatefilters));
  app->settings.intro_done = TRUE;
  apply_theme(app);
  apply_sidebar(app);
  settings_save(app);
  apply_filter(app, app->settings.block);
  WebKitCookieManager *cookie =
    webkit_network_session_get_cookie_manager(webkit_network_session_get_default());
  webkit_cookie_manager_set_accept_policy(cookie, app->settings.crosssite
    ? WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY : WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS);
}

static void settings_ok(GtkButton *b, gpointer data) {
  (void)b;
  SettingsUi *ui = data;
  settings_apply(ui);
  gtk_window_destroy(GTK_WINDOW(ui->win));
  maybe_update_filters(ui->app);
}

static void settings_check_now(GtkButton *b, gpointer data) {
  (void)b;
  SettingsUi *ui = data;
  settings_apply(ui);
  if (ui->app->fetching) { set_status(ui->app, "Filter check already running"); return; }
  fetch_filters(ui->app);
}

static void settings_dialog(App *app, gboolean intro) {
  SettingsUi *ui = g_new0(SettingsUi, 1);
  ui->app = app;
  ui->win = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(ui->win), intro ? "Welcome to Quiet" : "Quiet settings");
  gtk_window_set_transient_for(GTK_WINDOW(ui->win), GTK_WINDOW(app->window));
  gtk_window_set_default_size(GTK_WINDOW(ui->win), intro ? 520 : 420, -1);
  if (intro) gtk_window_set_modal(GTK_WINDOW(ui->win), TRUE);
  g_signal_connect(ui->win, "destroy", G_CALLBACK(settings_ui_free), ui);

  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_margin_start(box, 12);
  gtk_widget_set_margin_end(box, 12);
  gtk_widget_set_margin_top(box, 12);
  gtk_widget_set_margin_bottom(box, 12);
  if (intro) {
    GtkWidget *welcome = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *title = gtk_label_new("Welcome to Quiet");
    GtkWidget *body = gtk_label_new(INTRO_TEXT);
    gtk_widget_add_css_class(title, "welcome-title");
    gtk_widget_add_css_class(body, "welcome");
    gtk_label_set_wrap(GTK_LABEL(body), TRUE);
    gtk_label_set_xalign(GTK_LABEL(title), 0.0);
    gtk_label_set_xalign(GTK_LABEL(body), 0.0);
    gtk_widget_set_margin_bottom(welcome, 6);
    gtk_box_append(GTK_BOX(welcome), title);
    gtk_box_append(GTK_BOX(welcome), body);
    gtk_box_append(GTK_BOX(box), welcome);
  }
  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
  gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
  int row = 0;

  const char *labels[] = {"DuckDuckGo", "Google", "Bing", "Brave", "Custom template", NULL};
  ui->provider = gtk_drop_down_new_from_strings(labels);
  guint active = 4;
  for (guint i = 0; i < 4; i++)
    if (g_strcmp0(app->settings.search, PROVIDERS[i]) == 0 ||
        (i == 0 && g_strcmp0(app->settings.search, "duckduckgo") == 0)) active = i;
  gtk_drop_down_set_selected(GTK_DROP_DOWN(ui->provider), active);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Search engine"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->provider, 1, row++, 1, 1);

  ui->custom = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(ui->custom), "https://.../?q={q}");
  if (active == 4) gtk_editable_set_text(GTK_EDITABLE(ui->custom), app->settings.search);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Custom template"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->custom, 1, row++, 1, 1);

  ui->home = gtk_entry_new();
  gtk_editable_set_text(GTK_EDITABLE(ui->home), app->settings.home);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Home page"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->home, 1, row++, 1, 1);

  const char *theme_labels[] = {"Dark", "Light", NULL};
  ui->theme = gtk_drop_down_new_from_strings(theme_labels);
  gtk_drop_down_set_selected(GTK_DROP_DOWN(ui->theme),
                             g_strcmp0(app->settings.theme, "light") == 0 ? 1 : 0);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Theme"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->theme, 1, row++, 1, 1);

  const char *accent_labels[] = {"Blue", "Purple", "Green", "Orange", "Pink", NULL};
  ui->accent = gtk_drop_down_new_from_strings(accent_labels);
  for (guint i = 0; i < G_N_ELEMENTS(ACCENTS); i++)
    if (g_strcmp0(app->settings.accent, ACCENTS[i]) == 0)
      gtk_drop_down_set_selected(GTK_DROP_DOWN(ui->accent), i);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Accent"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->accent, 1, row++, 1, 1);

  ui->compact = gtk_check_button_new_with_label("Compact layout");
  gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->compact), app->settings.compact);
  gtk_grid_attach(GTK_GRID(grid), ui->compact, 0, row++, 2, 1);

  const char *side_labels[] = {"Left", "Right", NULL};
  ui->sidebar = gtk_drop_down_new_from_strings(side_labels);
  gtk_drop_down_set_selected(GTK_DROP_DOWN(ui->sidebar),
                             g_strcmp0(app->settings.sidebar, "right") == 0 ? 1 : 0);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Tab sidebar"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->sidebar, 1, row++, 1, 1);

  ui->sidebar_width = gtk_spin_button_new_with_range(120, 360, 10);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->sidebar_width), app->settings.sidebar_width);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Sidebar width"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->sidebar_width, 1, row++, 1, 1);

  ui->corners = gtk_spin_button_new_with_range(0, 24, 1);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->corners), app->settings.corners);
  gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Corner radius"), 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->corners, 1, row++, 1, 1);

  ui->block = gtk_check_button_new_with_label("Block ads and trackers");
  ui->httpsfirst = gtk_check_button_new_with_label("Try HTTPS first");
  ui->crosssite = gtk_check_button_new_with_label("Block third-party cookies");
  ui->restore = gtk_check_button_new_with_label("Restore previous session");
  ui->updatefilters = gtk_check_button_new_with_label("Update filter list daily");
  gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->block), app->settings.block);
  gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->httpsfirst), app->settings.httpsfirst);
  gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->crosssite), app->settings.crosssite);
  gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->restore), app->settings.restore);
  gtk_check_button_set_active(GTK_CHECK_BUTTON(ui->updatefilters), app->settings.updatefilters);
  gtk_grid_attach(GTK_GRID(grid), ui->block, 0, row++, 2, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->httpsfirst, 0, row++, 2, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->crosssite, 0, row++, 2, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->restore, 0, row++, 2, 1);
  gtk_grid_attach(GTK_GRID(grid), ui->updatefilters, 0, row++, 2, 1);
  gtk_box_append(GTK_BOX(box), grid);

  GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *check = gtk_button_new_with_label("Check now");
  GtkWidget *cancel = gtk_button_new_with_label("Cancel");
  GtkWidget *ok = gtk_button_new_with_label(intro ? "Finish" : "Save");
  if (intro) gtk_widget_set_visible(cancel, FALSE);
  g_signal_connect(check, "clicked", G_CALLBACK(settings_check_now), ui);
  g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy), ui->win);
  g_signal_connect(ok, "clicked", G_CALLBACK(settings_ok), ui);
  gtk_box_append(GTK_BOX(buttons), check);
  gtk_box_append(GTK_BOX(buttons), cancel);
  gtk_box_append(GTK_BOX(buttons), ok);
  gtk_box_append(GTK_BOX(box), buttons);
  gtk_window_set_child(GTK_WINDOW(ui->win), box);
  gtk_window_present(GTK_WINDOW(ui->win));
}

/* --- actions and full keyboard table ------------------------------------ */
/* Shortcuts: new tab, close tab, reopen closed tab, focus address, reload,
 * back, forward, find, bookmark, history, bookmarks, downloads, reading mode,
 * hide element, split view, settings. */

static void save_session(App *app) {
  char *path = cfg_path("session.tsv");
  FILE *f = g_fopen(path, "w");
  if (f) {
    for (guint i = 0; i < app->tabs->len; i++) {
      Tab *tab = g_ptr_array_index(app->tabs, i);
      const char *uri = webkit_web_view_get_uri(tab->web);
      if (!uri || !*uri || g_str_has_prefix(uri, "about:")) continue;
      const char *title = webkit_web_view_get_title(tab->web);
      char *a = tsv_field(title && *title ? title : uri), *b = tsv_field(uri);
      fprintf(f, "%s\t%s\n", a, b);
      g_free(a);
      g_free(b);
    }
    fclose(f);
  }
  g_free(path);
}

static void next_tab(App *app) {
  if (app->mru->len < 2) { set_status(app, "No other tab"); return; }
  select_tab(app, g_ptr_array_index(app->mru, 1));
}

static void copy_url(App *app) {
  WebKitWebView *web = active_web(app);
  const char *uri = web ? webkit_web_view_get_uri(web) : NULL;
  if (uri && *uri) {
    gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), uri);
    set_status(app, "Page URL copied");
  }
}

static void paste_done(GObject *source, GAsyncResult *res, gpointer data) {
  App *app = data;
  char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), res, NULL);
  if (text) {
    char *uri = address_to_uri(app, text);
    WebKitWebView *web = active_web(app);
    if (uri && web) webkit_web_view_load_uri(web, uri);
    g_free(uri);
    g_free(text);
    set_status(app, "Opened copied link");
  }
}

static void paste_go(App *app) {
  gdk_clipboard_read_text_async(gdk_display_get_clipboard(gdk_display_get_default()), NULL, paste_done, app);
}

static void do_action(const char *name, App *app) {
  if (!g_strcmp0(name, "new-tab")) { tab_new(app, NULL); gtk_widget_grab_focus(app->entry); }
  else if (!g_strcmp0(name, "close-tab")) { if (app->current) tab_close(app, app->current); }
  else if (!g_strcmp0(name, "reopen-tab")) reopen_tab(app);
  else if (!g_strcmp0(name, "focus-address")) gtk_widget_grab_focus(app->entry);
  else if (!g_strcmp0(name, "reload")) { if (active_web(app)) webkit_web_view_reload(active_web(app)); }
  else if (!g_strcmp0(name, "back")) { if (active_web(app)) webkit_web_view_go_back(active_web(app)); }
  else if (!g_strcmp0(name, "forward")) { if (active_web(app)) webkit_web_view_go_forward(active_web(app)); }
  else if (!g_strcmp0(name, "find")) {
    gtk_widget_set_visible(app->find_box, TRUE);
    gtk_widget_grab_focus(app->find_entry);
    gtk_editable_select_region(GTK_EDITABLE(app->find_entry), 0, -1);
  }
  else if (!g_strcmp0(name, "close-find")) find_close(app);
  else if (!g_strcmp0(name, "bookmark")) bookmark_toggle(app);
  else if (!g_strcmp0(name, "history")) list_dialog(app, "History", "history.tsv", FALSE);
  else if (!g_strcmp0(name, "bookmarks")) list_dialog(app, "Bookmarks", "bookmarks.tsv", FALSE);
  else if (!g_strcmp0(name, "downloads")) list_dialog(app, "Downloads", "downloads.tsv", TRUE);
  else if (!g_strcmp0(name, "reading")) {
    run_js(app, "window.quietRead&&window.quietRead()");
    set_status(app, "Reading mode toggled");
  }
  else if (!g_strcmp0(name, "hide")) {
    run_js(app, "window.quietHide&&window.quietHide()");
    set_status(app, "Click an element to hide it");
  }
  else if (!g_strcmp0(name, "split")) {
    app->split = !app->split;
    if (app->current) {
      if (app->split) ensure_side(app, app->current);
      if (app->current->side)
        gtk_widget_set_visible(GTK_WIDGET(app->current->side), app->split);
    }
    set_status(app, app->split ? "Split view on" : "Split view off");
  }
  else if (!g_strcmp0(name, "settings")) settings_dialog(app, FALSE);
  else if (!g_strcmp0(name, "next-tab")) next_tab(app);
  else if (!g_strcmp0(name, "copy-url")) copy_url(app);
  else if (!g_strcmp0(name, "paste-go")) paste_go(app);
}

static void on_action(GSimpleAction *a, GVariant *v, gpointer data) {
  (void)v;
  do_action(g_action_get_name(G_ACTION(a)), data);
}

static void on_destroy(GtkWindow *win, gpointer data) {
  (void)win;
  save_session(data);
}

static void restore_tabs(App *app) {
  if (app->settings.restore) {
    char *path = cfg_path("session.tsv"), *text = NULL;
    if (g_file_get_contents(path, &text, NULL, NULL)) {
      char **lines = g_strsplit(text, "\n", -1);
      for (char **p = lines; *p && **p; p++) {
        char **kv = g_strsplit(*p, "\t", 2);
        const char *uri = kv[1] ? kv[1] : kv[0];
        if (uri && *uri) tab_new(app, uri);
        g_strfreev(kv);
      }
      g_strfreev(lines);
      g_free(text);
    }
    g_free(path);
  }
  if (!app->tabs->len) tab_new(app, NULL);
}

static void on_activate(GtkApplication *gapp, gpointer data) {
  (void)data;
  App *app = g_new0(App, 1);
  app->gapp = gapp;
  app->dir = g_build_filename(g_get_user_config_dir(), "quiet", NULL);
  g_mkdir_with_parents(app->dir, 0700);
  app->tabs = g_ptr_array_new();
  app->mru = g_ptr_array_new();
  app->closed = g_ptr_array_new();
  settings_load(app);
  bangs_load(app);
  gboolean first_run = !app->settings.intro_done;

  WebKitNetworkSession *session = webkit_network_session_get_default();
  webkit_network_session_set_itp_enabled(session, TRUE);
  webkit_cookie_manager_set_accept_policy(
    webkit_network_session_get_cookie_manager(session),
    app->settings.crosssite ? WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY
                            : WEBKIT_COOKIE_POLICY_ACCEPT_ALWAYS);
  setup_scripts(app);
  setup_blocker(app);

  app->window = gtk_application_window_new(gapp);
  gtk_window_set_title(GTK_WINDOW(app->window), "Quiet");
  gtk_window_set_default_size(GTK_WINDOW(app->window), 1100, 720);
  g_signal_connect(app->window, "destroy", G_CALLBACK(on_destroy), app);

  GtkWidget *header = gtk_header_bar_new();
  GtkWidget *back = gtk_button_new_from_icon_name("go-previous-symbolic");
  GtkWidget *fwd = gtk_button_new_from_icon_name("go-next-symbolic");
  GtkWidget *reload = gtk_button_new_from_icon_name("view-refresh-symbolic");
  gtk_header_bar_pack_start(GTK_HEADER_BAR(header), back);
  gtk_header_bar_pack_start(GTK_HEADER_BAR(header), fwd);
  gtk_header_bar_pack_start(GTK_HEADER_BAR(header), reload);

  app->entry = gtk_entry_new();
  gtk_widget_set_hexpand(app->entry, TRUE);
  gtk_entry_set_placeholder_text(GTK_ENTRY(app->entry), "Type an address or search");
  gtk_header_bar_set_title_widget(GTK_HEADER_BAR(header), app->entry);

  app->find_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
  app->find_entry = gtk_search_entry_new();
  GtkWidget *find_prev = gtk_button_new_from_icon_name("go-previous-symbolic");
  GtkWidget *find_next = gtk_button_new_from_icon_name("go-next-symbolic");
  GtkWidget *find_close_button = gtk_button_new_from_icon_name("window-close-symbolic");
  gtk_box_append(GTK_BOX(app->find_box), app->find_entry);
  gtk_box_append(GTK_BOX(app->find_box), find_prev);
  gtk_box_append(GTK_BOX(app->find_box), find_next);
  gtk_box_append(GTK_BOX(app->find_box), find_close_button);
  gtk_widget_set_visible(app->find_box, FALSE);
  gtk_header_bar_pack_end(GTK_HEADER_BAR(header), app->find_box);
  app->status = gtk_label_new("");
  gtk_widget_set_hexpand(app->status, FALSE);
  gtk_header_bar_pack_end(GTK_HEADER_BAR(header), app->status);
  gtk_window_set_titlebar(GTK_WINDOW(app->window), header);

  app->list = gtk_list_box_new();
  gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->list), GTK_SELECTION_SINGLE);
  app->tab_scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(app->tab_scroll), app->list);
  app->stack = gtk_stack_new();
  gtk_widget_set_hexpand(app->stack, TRUE);
  app->paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_paned_set_start_child(GTK_PANED(app->paned), app->tab_scroll);
  gtk_paned_set_end_child(GTK_PANED(app->paned), app->stack);
  gtk_paned_set_position(GTK_PANED(app->paned), 180);
  gtk_window_set_child(GTK_WINDOW(app->window), app->paned);

  g_signal_connect(app->list, "row-selected", G_CALLBACK(on_row_selected), app);
  g_signal_connect(app->entry, "activate", G_CALLBACK(on_entry_activate), app);
  g_signal_connect(app->find_entry, "search-changed", G_CALLBACK(find_search), app);
  g_signal_connect(app->find_entry, "activate", G_CALLBACK(find_activate), app);
  g_signal_connect(find_prev, "clicked", G_CALLBACK(find_step), app);
  g_signal_connect(find_next, "clicked", G_CALLBACK(find_step), app);
  g_signal_connect_swapped(find_close_button, "clicked", G_CALLBACK(find_close), app);
  g_signal_connect(back, "clicked", G_CALLBACK(on_back), app);
  g_signal_connect(fwd, "clicked", G_CALLBACK(on_forward), app);
  g_signal_connect(reload, "clicked", G_CALLBACK(on_reload), app);

  struct {
    const char *name;
    const char *accels[3];
  } keys[] = {
    {"new-tab", {"<Control>t", NULL}},
    {"close-tab", {"<Control>w", NULL}},
    {"reopen-tab", {"<Control><Shift>t", NULL}},
    {"focus-address", {"<Control>l", "<Alt>d", NULL}},
    {"reload", {"<Control>r", "F5", NULL}},
    {"back", {"<Alt>Left", NULL}},
    {"forward", {"<Alt>Right", NULL}},
    {"find", {"<Control>f", NULL}},
    {"close-find", {"Escape", NULL}},
    {"bookmark", {"<Control>d", NULL}},
    {"history", {"<Control>h", NULL}},
    {"bookmarks", {"<Control><Shift>b", NULL}},
    {"downloads", {"<Control>j", NULL}},
    {"reading", {"<Control><Shift>r", NULL}},
    {"hide", {"<Control><Shift>h", NULL}},
    {"split", {"<Control><Shift>s", NULL}},
    {"settings", {"<Control>comma", NULL}},
    {"next-tab", {"<Control>Tab", NULL}},
    {"copy-url", {"<Control><Shift>c", NULL}},
    {"paste-go", {"<Control><Shift>v", NULL}},
  };
  for (guint i = 0; i < G_N_ELEMENTS(keys); i++) {
    GSimpleAction *a = g_simple_action_new(keys[i].name, NULL);
    g_signal_connect(a, "activate", G_CALLBACK(on_action), app);
    g_action_map_add_action(G_ACTION_MAP(app->window), G_ACTION(a));
    char *name = g_strdup_printf("win.%s", keys[i].name);
    gtk_application_set_accels_for_action(gapp, name, keys[i].accels);
    g_free(name);
  }

  apply_theme(app);
  apply_sidebar(app);
  restore_tabs(app);
  gtk_window_present(GTK_WINDOW(app->window));
  if (first_run) settings_dialog(app, TRUE);
  else maybe_update_filters(app);
}

int main(int argc, char **argv) {
  /* WebKit's sandbox needs /proc/sys, which proot/containers may hide. */
  if (!g_getenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS") &&
      access("/proc/sys/kernel/overflowuid", R_OK) != 0)
    g_setenv("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1", TRUE);
  GtkApplication *app = gtk_application_new("org.szco.Quiet", G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
  int status = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  return status;
}
