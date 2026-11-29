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
  gboolean block, httpsfirst, crosssite, restore, updatefilters;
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
  GtkWidget *find_box, *find_entry;
  GPtrArray *tabs;
  Tab *current;
  GPtrArray *closed; /* closed tab URIs, last = most recent */
  Settings settings;
  char *dir, *filter_sha;
  WebKitUserContentFilter *filter;
  WebKitUserScript *script;
  gboolean split, active_side, download_wired, fetching;
  int next_id;
};

/* Offline fallback: shipped filters.txt snapshot, plain hostnames only. */
static const char *FALLBACK_HOSTS =
  "click.transactional.agoda.com\nwattpad.com\nemail-analytics.meetup.com\nmyanimelist.net\nrd.remove.bg\n"
  "mg.mail.notion.so\nlink.nzz.ch\nvoz.vn\ndelighted.com\nsnl.patch.com\nlink.patch.com\npianoencyclopedia.com\n"
  "tlr.stripocdn.email\navforums.com\nsahibinden.com\nr.mail.wowvegas.com\nhubspotlinks.com\n"
  "hubspotlinksstarter.com\nhubspotemail.net\ncineplex.de\ncloudns.net\nwashingtonpost.com\n"
  "ondemandmsg.sbs.com.au\nbuyandship.com.sg\nconvertkit-mail.com\ntopuniversities.com\nmail.adobe.com\n"
  "dropbox.com\ngoogle.com\ntwoo.com\ncommunications.yahoo.com\ncomms.yahoo.net\ntes.com\nmail.odysee.com\n"
  "digital-eliteboard.com\nfranzis.de\nyoutube.com\nhelpscout.net\nsparkpostmail2.com\ninoreader.com\n"
  "softorbits.com\nhippovideo.co\nstatic.adsugar.ch\necmweb.com\nnewsletter.adnz.co\nmaillist-manage.net\n"
  "k-trk.com\nnetline.com\ntracker.bannerflow.com\nrs6.net\nt.en25.com\nmail.beehiiv.com\nemltrk.com\n"
  "bloomreach.co\ncmail19.com\nmail.lbry.com\nco.in\namazonaws.com\nbeacon.min.js\neloqua.js\n"
  "file-downloads.outbound-links.js\ngatracking.js\nhash.outbound-links.js\noutbound-links.file-downloads.js\n"
  "outbound-links.tagged-events.js\npageview-props.js\npageview-props.tagged-events.js\n"
  "revenue.tagged-events.js\nskimlinks.js\ntagged-events.outbound-links.js\ntagged-events.revenue.js\n"
  "v4.analytics\nacemlna.com\nacemlnb.com\nalcmpn.com\nanimatebookstore.com\naozorabank.co.jp\n"
  "app.returnpath.net\naveda.com\nawstrack.me\nbackblaze.com\nbackcountry.com\nbahn.de\nbenchurl.com\n"
  "bhphotovideo.com\nbirdsend.net\nbluekai.com\nbmetrack.com\nbosch-homecomfort.com\ncmail20.com\ncrsend.com\n"
  "ct.sendgrid.net\ncuenote.jp\ndelivery-status.com\ndemdex.net\ndoctolib.de\ndoubleclick.net\nduolingo.com\n"
  "efeedbacktrk.com\nelaine-asp.de\nemlfiles4.com\nepicgames.com\neurowings.com\neventim.de\n"
  "everestengagement.com\neviq.org.au\nexponea.com\nfacebook.com\nfiverr.com\nflipboard.com\ngetblueshift.com\n"
  "getsendmail.com\ngoodwell18.com\ngoogle-analytics.com\ngruene.de\nhilton.com\nhootsuite.com\nimgur.com\n"
  "info.kansaimiraibank.co.jp\ninformz.net\ninnologica.com\nintercom-mail.com\ninxmail-commerce.com\n"
  "inxserver.com\nkeap-link003.com\nkeap-link004.com\nkeap-link005.com\nkeap-link006.com\nkeap-link007.com\n"
  "keap-link008.com\nkeap-link009.com\nkeap-link010.com\nkeap-link011.com\nkeap-link012.com\nkeap-link013.com\n"
  "keap-link014.com\nkeap-link015.com\nkeap-link016.com\nkijiji.ca\nklclick.com\nklclick1.com\n"
  "lassuranceretraite.fr\nlist-manage.com\nmailbutler.io\nmailgun.patreon.com\nmaillist-manage.com\n"
  "members.babbel.com\nmgmailer.binance.com\nmicrosoft.com\nmightyape.co.nz\nmjt.lu\nmkt2684.com\nmkt51.net\n"
  "mozilla.org\nna1.hs-sales-engage.com\nna1.hubspotlinks.com\nne16.com\nnetcologne.de\nnordvpn.com\noculus.com\n"
  "online.costco.com\npersonaclick.com\npledgebox.com\npstmrk.it\npublish0x.com\nqualtrics.com\nquora.com\n"
  "recolution.de\nredsift.com\nrevolut.com\ns-pt.jp\nsamsung.net\nsecureserver.net\nsendcloud.net\n"
  "sendemail.gate.io\nsendibm1.com\nsendibt2.com\nsendibt3.com\nsimplicitycrm.com\nsmartrmail.co\nsmtp.net\n"
  "southwest.com\nsp1-brevo.net\nsparkpostmail.com\nsparkpostmail1.com\nspmailtechnol.com\nspmailtechnolo.com\n"
  "spreadshirt.net\nstarbucks.com\nsubstack.com\nsubstackcdn.com\ntelekom-dienste.de\ntheatlantic.com\ntitus.de\n"
  "tourlane.com\ntradewhy.cn\ntravelperk.com\ntravis-ci.com\ntripadvisor.com\nuseinsider.com\nvzbv.de\n"
  "warehousefashion.com\nwebex.com\nwix.com\nzalando.com\nzippingcare.com\nimg.promio-connect.com\n"
  "omni.soundestlink.com\n1.1.1.l80.js\nn.2.1.js\nn.2.1.l50.js\nn.2.1.l60.js\n00px.net\n03d1265eb7.com\n"
  "094kk.com\n0c5351790d.com\n0cf.io\n123apps.com\n143flix.com\n163.com\n1pdata.app\n1rx.io\n2020mustang.com\n"
  "21wiz.com\n247-inc.net\n24smi.net\n255md.com\n2cnt.net\n2gis.ru\n2mdn.net\n2o7.net\n2trk.info\n2xclick.ru\n"
  "2xclock.com\n3-q.cc\n3354797.com\n33across.com\n360.cn\n360yield.com\n3ebra.net\n3gl.net\n3lift.com\n"
  "3pkf5m0gd.com\n451.io\n484930494.com\n4dex.io\n4dsply.com\n4strokemedia.com\n50bangzh.com\n51.la\n53kf.com\n"
  "58.com\n58.com.cn\n58cdn.com.cn\n5949390294.com\n6025be1756.com\n60ah.com\n6opo.com\n6sc.co\n6sense.com\n"
  "7ad.org\n7db8cf0dcd.com\n7eer.net\n7gra.us\n7kprtners.com\n7seasky.com\n91app.io\na-mo.net\na-mx.com\n"
  "a28bedd7c2.com\na3kvau184uea.com\na594065edc.com\na8.net\nab-ct.ru\nabaadvertisement.com\nabacusemedia.com\n"
  "abcsinsights.com\nabr.ge\nabtasty.com\nabtshield.com\nabv.bg\naccdab.net\naccesstrade.net\n"
  "acclaimedbread.com\nacecounter.com\naceplanet.co.kr\nacint.net\nacq.io\nacrosspf.com\nacstat.com\n"
  "action-mcfr.ru\nactonsoftware.com\nacuityplatform.com\nacustomizedgift.com\nad-m.asia\nad-plus.com.tr\n"
  "ad-score.com\nad-srv.net\nad-stir.com\nad-tech.ru\nad-track.jp\nad.gt\nad4989.co.kr\nadaether.com\n"
  "adalyser.com\nadangle.online\nadaraanalytics.com\nadbestnet.com\nadbro.me\nadcdnweb.site\nadclickad.com\n"
  "adcrew.co\naddoor.net\nadentifi.com\nadexo.ir\nadfixus.com\nadforge.io\nadform.net\nadfox.ru\nadgebra.co.in\n"
  "adgeek.net\nadgile.media\nadglare.net\nadhese.com\nadhigh.net\nadhouseapi.com\nadiam.tech\nadinc.kr\n"
  "adingo.jp\nadinsight.co.kr\nadipolo.live\nadition.com\naditude.cloud\nadjust.com\nadkernel.com\n"
  "adleadevent.com\nadlightning.com\nadlook.tech\nadlpo.com\nadman.gr\nadmanmedia.com\nadmaru.com\nadmaru.net\n"
  "admaster.cc\nadmatic.com.tr\nadmatic.de\nadmatrix.jp\nadmd.ink\nadmedo.com\nadmicro.vn\nadmixer.co.kr\n"
  "admixer.net\nadmon.pro\nadmost.com\nadnami.io\nadnml.net\nadnpbs.com\nadnuntius.com\nadnuntius.delivery\n"
  "adnxs-simple.com\nadnxs.com\nadnxs.net\nadnxtr.com\nadnz.co\nadobe.com\nadobe.io\nadobecqms.net\nadobedc.net\n"
  "adocean.pl\nadop.cc\nadotmob.com\nadovid.com\nadplay.ru\nadplsr.com\nadpnut.com\nadpool.bet\nadprime.com\n"
  "adprimus.com\nadpushup.com\nadradv.io\nadrecover.com\nadretriever.com\nadriver.ru\nadroll.com\nadrsbl.io\n"
  "adrta.com\nads-bidfuse.com\nads-radiantfusion.co\nads-rtbdemand.com\nads-tinyorbit.com\nadsafeprotected.com\n"
  "adsbetnet.com\nadscale.de\nadsco.re\nadseedtech.com\nadsinteractive.com\nadskeeper.com\nadsmovil.com\n"
  "adsninja.ca\nadsok.co\nadspector.io\nadspector.ru\nadspeed.net\nadspend.space\nadspsp.com\nadsrvr.cn\n"
  "adsrvr.org\nadstk.io\nadswizz.com\nadsxtits.com\nadtarget.biz\nadtarget.com.tr\nadtarget.me\nadtdp.com\n"
  "adtec.ru\nadtech.ink\nadtechmon.com\nadtelligent.com\nadthrive.com\nadtng.com\nadtonos.com\nadtriba.com\n"
  "adtscriptshark.com\nadup-tech.com\nadvanced-web-analytics.com\nadvangelists.com\nadvanseads.com\n"
  "adventive.com\nadventori.com\nadvertising.com\nadvertserve.com\nadvertune.com\nadvividnetwork.com\n"
  "advmusic.com\nadvolve.io\nadwebcode.gr\nadx.bid\nadx.com.ru\nadxserve.com\nadzerk.net\naedi.ai\naf-110.com\n"
  "affec.tv\naffiliations.site\naffinity.com\nafilio.com.br\nafp.ai\nafrdtech.com\naftervelvet.com\nagency2.ru\n"
  "agenteimmobiliare.info\naggle.net\nagilesrv.com\nagilone.com\nagkn.com\nagl002.online\nagl010.pro\nagrvt.com\n"
  "agtcmuohbt.in\nahrefs.com\naidata.io\naidemsrv.com\naifpleasurebeh.org\naihelp.net\naimroas.com\naino7.sbs\n"
  "airbridge.io\nairshedcoart.com\nairtory.com\naisdr.com\naiservice.vn\naisiteanalytics.com\naivideofeed.com\n"
  "aj1047.online\naj1559.online\naj1907.online\naj1987.online\naj2438.online\naj2532.bid\najscdn.com\n"
  "akfzziowsd.in\naksiamp.com\nakstat.io\nal-adtech.com\nalaphoid.com\nalbacross.com\nalchemer.eu\n"
  "alchemyx.tech\nalfalfaemployeeresource.com\nalfasense.com\nalfasns.com\nalgolia.io\naliapp.org\nalibaba.com\n"
  "aliexpress.com\naliyun.com\nalketech.eu\nalkimi-onboarding.com\nallowtohimselfew.org\nallyable.com\nalm.com\n"
  "alma-amr.net\nalocdn.com\nalphonso.tv\nalpixtrack.com\naltergeo.ru\naltitude-arena.com\naltmetric.com\n"
  "amateur.tv\namazon-adsystem.com\namcdn.vn\namgs5.com\namildarrobomb.com\namocrm.ru\namplitude.com\n"
  "ampscamp.net\namspbs.com\namung.us\namx1.net\namxrtb.com\nanalyt.ir\nanalytics-egain.com\n"
  "analytics-event.com\nanalytics-sm.com\nanalyticssystems.net\nanalyze.ly\nandata.ru\nandbeyond.media\n"
  "andthoughmy.org\nangularpoppyrobbing.com\nanimeapp.org\naniview.com\nannalect.com\nannualunion.com\n"
  "anonymised.io\nanura.io\nanyadx.live\nanyclip.com\nanyrtb.com\naoneroom.com\naotter.net\nap.org\naparat.com\n"
  "apester.com\napi-taboola.com\napiarydata.net\naplo-evnt.com\naplu.io\napollo.io\napp-us1.com\napp.link\n"
  "appdynamics.com\nappier.net\napplovin.com\nappocean.media\nappointeeivyspongy.com\nappsci.io\nappsflyer.com\n"
  "appsflyersdk.com\napptracer.ru\naprtx.com\naralego.com\naralego.net\narcade.software\narchive-digger.com\n"
  "arnedtolethi.com\naroundcommoditysway.com\narrivalist.com\naseasky.link\naserve1.net\naskjdhaa.com\n"
  "askmiso.com\naskspot.io\nasmaraku.com\naso1.net\nassertcom.de\nassetsconfigcdn.org\nastarsbuilding.com\n"
  "astonishlandmassnervy.com\nastoopolitet.org\nastronautlividlyreformer.com\nastutebot.com\nat-o.net\n"
  "atgsvcs.com\nathena-tech.eu\nati-host.net\natlas-3ib.com\natlassian.com\natlassian.net\natmtd.com\natp.fox\n"
  "atpnd.com\natpodqbap.in\natraffic.ru\natsptp.com\nattentivemobile.com\nattntags.com\natwola.com\n"
  "audioeye.com\naudiretrade.fm\naudrte.com\nauone.jp\naustraliarevival.com\nauth.inc\nautofaq.ai\n"
  "autoplicity.com\navaamo.com\navads.live\navads.net\navantisvideo.com\navito.ru\navmws.com\navplayer.com\n"
  "awdeliverynet.com\naweber.com\nawin1.com\nawmcdn.net\nawoo.org\nawpya.com\nax5.co\naxept.io\naxgbr.com\n"
  "axis-marketplace.com\naxon.ai\naxonix.com\nay.delivery\nayads.co\nazerion.com\nazshopp.com\nazure.com\n"
  "b0e8.com\nb2c.com\nb7510.com\nb9k4b9o7hlv1ml.cfd\nbackmarket.io\nbadlandlispyippee.com\nbaidu.com\n"
  "baidustatic.com\nbambuser.com\nbance.jp\nbangchak.co.th\nbankingbloatedcaptive.com\nbannerflow.net\n"
  "baqend.com\nbartererfaxtingling.com\nbashirian.biz\nbbrdbr.com\nbce.ca\nbcebos.com\nbdg.com\nbeeg.porn\n"
  "beehiiv.com\nbeeline.ru\nbeesads.com\nbeesratyou.com\nbelk.com\nbescore.com\nbesoccerapps.com\n"
  "bestcontentwork.top\nbestreviews.com\nbetrad.com\nbetwayafrica.com\nbetweendigital.com\n"
  "beyondwickedmapping.org\nbfmio.com\nbgbstatic.com\nbidberry.net\nbidence.net\nbidgear.com\nbidgx.com\n"
  "bidmatic.io\nbidmyadz.com\nbidpapers.com\nbidr.io\nbids.ws\nbidster.net\nbidstreamserver.com\nbidswitch.net\n"
  "bidsxchange.com\nbidsxplayer.com\nbidsystem.ai\nbidtheatre.com\nbidvol.com\nbigavideos.com\nbigcrunch.com\n"
  "bigidcmp.cloud\nbigpoint.net\nbildsoectoph.com\nbilibili.com\nbing.com\nbing.net\nbirdpriceall.com\n"
  "biscuitbox.net\nbitmovin.com\nbitrix.info\nbitrix24.ru\nbitsighttech.com\nbizible.com\nbizibly.com\n"
  "bizrate.com\nbizris.com\nbizspring.net\nbk6bba-resources.com\nblackcrow.ai\nblackfire.io\n"
  "blackhawknetwork.com\nblacktoon66.com\nblazingserver.net\nblcdog.com\nbliink.io\nblis.com\nblismedia.com\n"
  "blockifyapp.com\nbloomreach.com\nbluebillywig.com\nbluecava.com\nblueconic.net\nbluecore.com\nbluehost.com\n"
  "bluetrafficstream.com\nblushafter.com\nbn.nr\nbn5x.net\nbobsleddomesticglandular.com\nbollyocean.com\n"
  "bongacams.com\nbotfaqtor.ru\nbotmaker.com\nbotman.ninja\nbotnot.io\nbounceexchange.com\nbouncex.net\n"
  "boxypluckunrelated.com\nbqstreamer.com\nbraintreegateway.com\nbranch.io\nbrand-display.com\nbrandcdn.com\n"
  "brandlock.io\nbrandmetrics.com\nbreadpayments.com\nbrealtime.com\nbrenavmi.in\nbrevo.com\nbricks-co.com\n"
  "brightcove.net\nbrightdata.com\nbrilliantchap.com\nbrilliantcollector.com\nbrilliantlocco.com\nbringads.ru\n"
  "broadstreetads.com\nbrowser-intake-datadoghq.com\nbrowser-intake-datadoghq.eu\n"
  "browser-intake-us3-datadoghq.com\nbrowser-intake-us5-datadoghq.com\nbrowsiprod.com\nbrsrvr.com\nbs-dante.ru\n"
  "bsky.app\nbtloader.com\nbttrack.com\nbtttag.com\nbucketlistbob.com\nbugherd.com\nbullionglidingscuttle.com\n"
  "bumlam.com\nbundlemoviepumice.com\nbunny.net\nbuzzfighter.com\nbuzzoola.com\nbxtag.com\nbydata.com\n"
  "byracucosopenu.com\nbyroundprince.com\nbyside.com\nbytedance.com\nbzcclandlord.com\nc00da2508c.com\nc212.net\n"
  "c3tag.com\ncadent.com\ncafemedia.com\ncalltouch.ru\ncam4.com\ncambaddies.com\ncampfirecroutondecorator.com\n"
  "cams.gratis\ncamsoda.com\ncapcom.gg\ncapra.solutions\ncaprofitx.com\ncapterra.com\ncapturehighered.net\n"
  "carbonfeverthink.com\ncaroda.io\ncarrotquest.app\ncartstack.com\ncasalemedia.com\ncatchmetrics.io\n"
  "catsnetwork.ru\ncbonds.ru\ncbox.ws\ncbso.uk.net\ncbx-rtb.com\nccaiplatform.com\nccgateway.net\ncctv.com\n"
  "cdn-fc.com\ncdn-net.com\ncdnfonts.com\ncdnwidget.com\nceltra.com\ncestosnumber.com\nchaatwallas.com\n"
  "chagnougroalry.net\nchaitin.com\nchannel.io\nchannelexco.com\nchartbeat.net\nchase.com\nchaseherbalpasty.com\n"
  "chat2desk.com\nchatango.com\nchatbot.com\nchatling.ai\nchatplus.jp\nchaturbate.com\nchatwoot.com\n"
  "cheqzone.com\nchestgoingpunch.com\nchilipiper.com\nchimpstatic.com\nchmsrv.com\nchnsrv.com\n"
  "chocolateplatform.com\nchubbyexemplaryhardiness.com\ncintnetworks.com\ncisco.com\ncitadelpathstatue.com\n"
  "citiservi.es\ncity-news.it\ncitydsp.com\ncitynews.ovh\ncivicscience.com\nck-ie.com\nclairedefermat.com\n"
  "clammyendearedkeg.com\nclarip.com\nclarity.ms\nclarium.io\nclaydar.com\nclean.gg\ncleanmediaads.com\n"
  "cleanmediaadserver.com\ncleansasve.com\ncleantalk.org\nclearbit.com\nclearnview.com\nclearout.io\n"
  "cleverwebserver.com\nclickadu.com\nclickadu.net\nclickagy.com\nclickcease.com\nclickcertain.com\n"
  "clickfraud.ru\nclickiocdn.com\nclickocean.io\nclickon.kr\nclickonometrics.pl\nclicktale.net\n"
  "clicktivatedstudio.com\nclicktripz.com\nclientgear.com\n"
  "clientside-collector-614357087518.us-central1.run.app\nclinch.co\nclink.cn\nclipcentric.com\nclipro.tv\n"
  "clips4sale.com\nclive.cloud\nclladss.com\nclmbtech.com\nclnmde.com\nclobberprocurertightwad.com\n"
  "cloudflareinsights.com\ncloudfrant.net\ncloudpayments.ru\ncluep.com\nclvrads.com\n"
  "cm360capture-7g5w7ywcuq-rj.a.run.app\ncncenter.cz\ncnn.com\ncnnd.vn\ncnt.my\ncnzz.com\ncoconts.com\n"
  "coffeefire.net\ncoframe.com\ncog-tr101.com\ncognigy.ai\ncognitivlabs.com\ncohesionapps.com\ncoinbase.com\n"
  "collectiveaudience.co\ncollegenet.com\ncolorsonchain.com\ncolossusssp.com\ncomagic.ru\ncomanicilikeiste.com\n"
  "comeet.co\ncometlytrack.com\ncomm100.io\ncommander1.com\ncommentcamarche.com\ncompany-target.com\nconcert.io\n"
  "conde.digital\ncondenastdigital.com\ncondorx.io\nconnatix.com\nconnect.aws\nconnectad.io\n"
  "connectedinteractive.com\nconnecto.io\nconnextra.com\nconsent.studio\nconsentag.eu\nconstantcontact.com\n"
  "consumerdebtnegotiation.com\ncontanuity.com\ncontentabc.com\ncontentdsp.com\ncontentexchange.me\n"
  "contentinsights.com\ncontentsfeed.com\ncontentsquare.net\ncontextads.live\ncontextweb.com\ncontimo.app\n"
  "contineljs.com\ncontobox.com\nconversionsapigateway.com\nconvertexperiments.com\nconvertful.com\nconviva.com\n"
  "cookie-script.com\ncookiebot.com\ncookiechimp.com\ncookiefirst.com\ncookiepro.com\ncookiesync-is.com\n"
  "cookieyes.com\ncoolretargeting.com\ncoomeet.com\ncoosync.com\ncootlogix.com\ncopper6.com\ncorewebvitals.io\n"
  "coupang.com\ncoveo.com\ncoverdistilltile.com\ncpex.cz\ncpmstar.com\ncpx.to\ncquotient.com\ncr-proxy.com\n"
  "cr-relay.com\ncrazyegg.com\ncreatejs.com\ncreative-serving.com\ncreativecdn.com\ncreativecommons.org\n"
  "creepy-frame.com\ncribnotes.jp\ncrisp.chat\ncriteo.com\ncriteo.net\ncrittereasilyhangover.com\ncrme7srv.com\n"
  "crsspxl.com\ncrwdcntrl.net\ncsdata3.com\ncsp.withgoogle.com\nctnsnet.com\nctobsnssdk.com\nctrltech.ai\n"
  "culsucqivn.in\nculturaltracking.ru\ncupbearergrowllurch.com\ncuralate.com\ncuriousmetal.com\ncurtarra.com\n"
  "customer.io\ncwi.re\ncwv.io\ncxense.com\ncxpublic.com\nd2-apps.net\nd2c.ne.jp\nd41.co\nd4e6b5b835.com\n"
  "daangn.com\ndable.io\ndadata.com.br\ndailymail.co.uk\ndarkpetalia.com\ndarks.live\ndarnobedienceupscale.com\n"
  "dashfi.dev\ndashly.app\ndata4.net\ndatadoghq.com\ndatadome.co\ndatadrivenpromotion.com\ndatafront.co\n"
  "datafyhq.com\ndatago.ru\ndatah04.com\ndatas3ntinel.com\ndatasteam.io\ndatatables.net\ndaum.net\ndc-tag.jp\n"
  "dcard.tw\ndcloud.net.cn\nddli.jp\nddmdp.net\nddos-guard.net\ndealer-leads.ca\ndebugbear.com\ndecagon.ai\n"
  "decibelinsight.net\ndeductgreedyheadroom.com\ndeep.bi\ndeepintent.com\ndefybrick.com\ndejam.net\n"
  "deliveryhero.net\ndelivra.com\ndemandbase.com\ndemandingoverdriveunthread.com\ndemandscience.com\n"
  "deputizepacifistwipe.com\ndesipearl.com\ndetiknetwork.com\ndetoxifylagoonsnugness.com\ndevconops.com\n"
  "diagramjawlineunhappy.com\ndialpad.com\ndianomi.com\ndigicert.com\ndiginetica.net\ndiginpat.com\n"
  "digital-services.solutions\ndigitalaudience.io\ndigitalcamp.co.kr\ndigitalcaramel.com\ndigitaleast.mobi\n"
  "digitalfirstmedia.com\ndigitalks.az\ndigitaltarget.ru\ndigitalvideoplatform.com\ndirectadvert.ru\ndireqt.ai\n"
  "discord.com\ndiscordapp.com\ndiscordapp.net\ndisqus.com\ndivisiondrearilyunfiled.com\ndiwhuteshu.com\n"
  "dmca.com\ndmm.co.jp\ndmm.com\ndmpxs.com\ndmrtx.com\ndmsik.com\ndmxleo.com\ndnacdn.net\ndnb.com\ndoceree.com\n"
  "docodoco.jp\ndocomo.ne.jp\ndodgyfactoidprecut.com\ndoem-0tpdlqj.com\ndonordrive.com\ndoppiostreams.com\n"
  "dotdigital-pages.com\ndotmetrics.net\ndotmetrics.rocks\ndotomi.com\ndoubleclick.uk.net\ndoubleverify.com\n"
  "doyoudi.com\ndpmsrv.com\ndreamserve.dev\ndrift-pixel.ai\ndriftingchef.com\ndriftpixel.live\n"
  "driverhugoverblown.com\ndropboxusercontent.com\ndscgirls.live\ndscsrv.com\ndsfmzp.com\ndsspn.com\ndst82e.com\n"
  "dsuntq.com\ndsx827.com\ndsxmn0.com\ndtexgc.com\ndtmtdc.com\ndtsan.net\ndtscdn.com\ndtscout.com\ndtssrv.com\n"
  "dtstmio.com\ndunsregistered.com\ndurunetwork.com\nduskparlor.com\ndv.tech\ndweokbdaxsr.in\ndxmdp.com\n"
  "dxtech.ai\ndynamicyield.com\ndynatrace.com\ne-goi.com\ne-planning.net\ne-rasaneh.ir\ne-volution.ai\n"
  "e6ui8pc.com\ne7cod.com\neacdn.com\neagle-insight.com\nearmuffpostnasalrisotto.com\n"
  "earringsatisfiedsplice.com\nebay.com\nebayadservices.com\nebis.ne.jp\nebxcdn.com\necal.com\neclick.vn\n"
  "econda-monitor.de\ned-sys.net\nedgetag.io\nediemidnightzombies.com\nedigitalsurvey.com\nednplus.com\n"
  "eechicha.com\neffirst.com\negain.cloud\negocdn.com\negotisticexcavateplywood.com\neigene.io\nekcs.us\n"
  "elementwidget.com\nelevenlabs.io\neln3ax.com\nelnnap.com\nelnod8.com\nelonreptiloid.com\neloqua.com\n"
  "elowriderst.com\neltiempo.co\nembed.ly\nembedly.com\nemberhush.com\nemberreel.com\nempowerlocal.co\n"
  "emxdgt.com\nendlesshandbaglinked.com\nendowmentoverhangutmost.com\nengage-x.io\nenomotia.com\nenrtx.com\n"
  "ensighten.com\nenviou.com.br\nenzymic.co\nepidermispushupvariable.com\neqads.com\nequally.ai\n"
  "equitystory.com\nerate.co.il\nergadx.com\nerodiumblanc.com\neskimi.com\nesm1.net\nesnlocco.com\n"
  "esportesdasorte.bet.br\nessencereferencetummy.com\netargetnet.com\netfflows.com\netracker.com\netracker.de\n"
  "etrade.com\neulerian.net\neum-appdynamics.com\neunow4u.com\neventim.com\neveresttech.net\neverlit.audio\n"
  "evolok.net\nevorra.net\nevyy.net\newdcloud.com\nexcavatenearbywand.com\nexco-pb.com\nexdynsrv.com\n"
  "exelator.com\nexitbee.com\nexoclick.com\nexosrv.com\nexperianmatch.info\nextmanagers.com\nextremereach.io\n"
  "eyeota.net\nezoic.com\nezoic.net\nezojs.com\nfacct.ru\nfacebook.net\nfactors.ai\nfam-8.net\nfam-ad.com\n"
  "farawayinstallation.com\nfarflung-switch.com\nfastcmp.com\nfatmedia.io\nfawnlux.com\nfbot.me\nfeathr.co\n"
  "featureassets.org\nfeaturegates.org\nfedoq.com\nfedy.io\nfeedad.com\nfeedify.info\nfeedify.net\nfeedmob.biz\n"
  "feednews.com\nfeewuptaurugri.net\nfegekejynewyhe.com\nfermataintima.com\nferoot.com\nfetnet.net\n"
  "ffbbbdc6d3c353211fe2ba39c9f744cd.com\nfh-wgt.com\nfhcdngroup.online\nfifa.com\nfigpii.com\nfilmy4kat.xyz\n"
  "find-searcher.com\nfinpri.com\nfirst-id.fr\nfirstimpression.io\nfirstview.gr\nfishboardcrew.com\n"
  "fishrobotflower.com\nfixidle.com\nflashb.id\nflashtalking.com\nflaticon.com\nflipdesk.workers.dev\nflipp.com\n"
  "flirtify.com\nflocdn.com\nflocktory.com\nflowcode.com\nflowplayer.com\nfloxis.tech\nflux.jp\nfly.codes\n"
  "flyingpress.com\nfmlabsonline.com\nfocas.jp\nfontshare.com\nfootbathmockerpurse.com\nfordonny.com\n"
  "forethought.ai\nformalhood.com\nformassembly.com\nformelamulae.com\nforroundprince.com\nforscprts.com\n"
  "forseasky.com\nforter.com\nfouanalytics.com\nfout.jp\nfpjs.io\nfpjscdn.net\nfpnpmcdn.net\nframer.com\n"
  "franecki.net\nfraud0.com\nfraudblocker.com\nfreespee.com\nfreestrip.chat\nfreshpaint-impression.com\n"
  "freshstore.cloud\nfrosmo.com\nfrozenpayerpregnant.com\nfrvr.com\nfsrv.io\nfst.onl\nftd.agency\nfullstory.com\n"
  "funkedigital.de\nfunmora.com\nfunnelfuel.io\nfunnelytics.io\nfuseplatform.net\nfusioncdn.com\nfutureplc.com\n"
  "fv9.xyz\nfwpixel.com\nfxiaoke.com\ng0d3b168877381-hvq24xlv4a-uc.a.run.app\ng2.com\ngaconnector.com\n"
  "gacraft.jp\ngaii.ai\ngamecontent.io\ngammaplatform.com\ngamoshi.io\ngarlicice.store\ngartner.com\n"
  "gatorapi.com\ngaug.es\ngayporn.live\ngbqofs.io\ngbss.io\ngcprivacy.com\ngcprivacy.id\ngdeslon.ru\n"
  "gear-hub.ru\ngeckochat.io\ngeistm.com\ngemius.pl\ngeniee.jp\ngenieesspv.jp\ngeniusmonkey.com\n"
  "gentle-report.com\ngentlefieldpattern.com\ngeoedge.be\ngeoip-js.com\ngeoproapp.com\nget4click.ru\ngetads.ru\n"
  "getallmedia.com\ngetblue.io\ngetcam4.com\ngetclicky.com\ngetdrip.com\ngetletterpress.com\ngetlimy.ai\n"
  "getnitropack.com\ngetpublica.com\ngetresponse.com\ngetrockerbox.com\ngetseam.ai\ngetsitecontrol.com\n"
  "getsitectrl.com\ngetsmartcontent.com\ngettopple.com\ngetwarmly.com\ngetyourguide.com\ngez.io\ngiosg.com\n"
  "giraff.io\ngist.ai\ngivebutter.com\ngivemelink.cc\ngjigle.com\ngladysway.com\nglassboxdigital.io\n"
  "glessorgoum.com\nglia.com\ngliacloud.com\ngliastudios.com\nglimmersmugglingsullen.com\nglobalsign.com\n"
  "globalsiteanalytics.com\nglomex.com\nglotgrx.com\nglove.fit\ngml-grp.com\ngmo-cybersecurity.com\n"
  "gmossp-sp.jp\ngmxes.com\ngnetrtb.com\ngnezdo.ru\ngnezdo2.ru\ngnnxes.com\ngo2net.com.ua\ngoadopt.io\n"
  "goadservices.com\ngobankingrates.com\ngodkc.com\ngodsave.lgbt\ngoinstore.com\ngokwik.co\ngokwik.io\n"
  "gonreommon.com\ngoogle.be\ngoogle.ca\ngoogle.co.in\ngoogle.de\ngoogle.fr\ngoogleadservices.com\n"
  "googlesyndication.com\ngosimplr.com\ngostatera.com\ngosuslugi.ru\ngotolstoy.com\ngpm-ssp.ru\ngpmdata.ru\n"
  "gptbots.ai\ngrancursosonline.com.br\ngrandiose-object.com\ngranify.com\ngrape.media\ngravitec.net\n"
  "gravito.net\ngreencolumnart.com\ngreencolumnblog.com\ngreentrafsa.com\ngreylabeldelivery.com\n"
  "gridsumdissector.com\ngroovinads.com\ngroup-ib.com\ngroupe-ldlc.com\ngrowingio.com\ngrowplow.events\n"
  "growthbuddy.app\ngrozgpage.click\ngrxchange.gr\ngsitrix.com\ngsspat.jp\ngssprt.jp\n"
  "gtm-server-side-midia-prod-cthqdrhrsa-tl.a.run.app\nguance.com\nguarantee-cdn.com\nguidegeek.com\n"
  "guidepaparazzisurface.com\ngukahdbam.com\ngumgum.com\ngunosy.com\nguoshipartners.com\ngyazo.com\nh-cdn.com\n"
  "h-f-a-4.com\nhackle.io\nhandsomelythumb.com\nhappierleads.com\nhappyleafmotion.com\nhatena.ne.jp\n"
  "havasedge.com\nhbrd.io\nhcn.health\nhdbkome.com\nhdbtop.com\nhdslb.com\nhdtube.porn\nhe7ll.com\n"
  "headlinesplus.com\nhealthroundprince.com\nheapanalytics.com\nheatmapcore.com\nhelcoiduncity.com\nhengam.io\n"
  "hentaigold.net\nherbgreencolumn.com\nherbstarsbuilding.com\nhexagon-analytics.com\nheyday.io\nheyhalda.com\n"
  "heytapmobi.com\nhhkld.com\nhideousplay.com\nhighcharts.com\nhihonor.com\nhinet.net\nhisavana.com\n"
  "histats.com\nhit.ua\nhmstats.com\nhockeystack.com\nholahupa.com\nholid.io\nholmesmind.com\nhostinger.com\n"
  "hot-india.com\nhotjar.com\nhotjar.io\nhp.com\nhrzn-nxt.com\nhs-analytics.net\nhs-banner.com\nhs-data.com\n"
  "hs-sites-eu1.com\nhs-sites-na2.com\nhs-sites.com\nhsforms.com\nhtplayground.com\nhubspot.com\nhubspot.net\n"
  "hubspotvideo.com\nhubvisor.io\nhufevuwoketujy.com\nhumblytics.com\nhushly.com\nhybrid.ai\nhypelab.com\n"
  "hyr.so\nhyros.com\ni-mobile.co.jp\ni2ad.jp\ni3f2.net\nia-dmp.com\nia.box\nib-ibi.com\nibruce.info\n"
  "icarasia.com\nicexyz.com\nicfcdn.com\niconvert.network\nid5-sync.com\nidealmedia.io\nidgesg.net\nidio.co\n"
  "idnes.cz\nidsequoia.ai\niesnare.com\nigaw.io\nigodigital.com\niheart.com\niid.jp\niionads.com\nilan.gov.tr\n"
  "iloptrex.com\nim-apps.net\nim.cz\nimagecutie.com\nimages-home.com\nimedia.cz\nimghosts.com\nimgzm.com\n"
  "impact-ad.jp\nimpact.com\nimpactify.media\nimpactserving.com\nimpct.site\nimperva.com\nimrworldwide.com\n"
  "imtwjwoasak.com\nin-smart.cn\ninappstory.ru\nincognia.com\nincontact.com\nincrementxserv.com\nindexww.com\n"
  "indiatimes.com\nindoleads.com\ninfeng.site\ninfinigrow.com\ninfinity-tracking.net\ninflu2.com\ninfogram.com\n"
  "infolinks.com\ninfostation.digital\ninfox.ru\ninfox.sg\ninfusionsoft.app\ninfusionsoft.com\ningage.tech\n"
  "iniquegearbox.com\ninmobi-choice.io\ninmobi.com\ninmobiapis.com\ninnity.com\ninnocraft.cloud\ninnovid.com\n"
  "inppcdn.com\ninpref.com\ninpwrd.net\ninsent.ai\ninsiad.com\ninside.chat\ninsiderdata360online.com\n"
  "insight-x.tech\ninsightexpressai.com\ninsightly.services\ninsisdomwitered.com\ninstagram.com\ninstana.io\n"
  "instaread.co\ninsticator.com\ninstiengage.com\ninstreamvideo.ru\ninsurads.com\nintelligems.io\n"
  "intellimize.co\nintellimizeio.com\nintentiq.com\nintentsify.io\ninteractive-circle.jp\nintercomcdn.eu\n"
  "intergient.com\ninteria.pl\ninterworksmedia.co.kr\nintimatediary.com\nintrack.ir\ninvestingchannel.com\n"
  "investis.com\ninvestisdigital.com\ninvoca.net\ninvol.co\nioam.de\niocnt.net\niol.it\nionos.com\niovation.com\n"
  "ip2c.net\nipblocker.io\niperceptions.com\nipify.org\nipinyou.com\nipmeta.io\niportal.ru\nipredictive.com\n"
  "ipresso.pl\niprom.net\niqm.com\niqzone.com\niqzonertb.live\nirs03.com\niseaskies.com\n"
  "isolatedovercomepasted.com\nispot.tv\nisstarsbuilding.com\nistudiosg.com\nitalia.it\niteratehq.com\n"
  "itsfogo.com\nitskiddien.club\nitstarsbuilding.com\nizooto.com\njackofftome.com\njam.dev\n"
  "janitorprecisiontrio.com\njanusaent.com\njcphi.com\njebbit.com\njennydanny.com\njerkmate.com\njhnwr.com\n"
  "jivo.ru\njivosite.com\njivox.com\njixie.io\njmosl.com\njoin-stories.com\njoinsubtext.com\n"
  "jollyoutdoorjogger.com\njournaldesfemmes.com\njournaldunet.fr\njoy-pepsico.eu\njp1media.com\njsrdn.com\n"
  "jubnaadserve.com\njuicer.cc\njuicyads.com\njundzeaqsodl.in\njuneworewyjyna.com\njunior-shine.com\n"
  "justpremium.com\njustwatch.com\njwplatform.com\njwplayer.com\njwpltx.com\nk-analytix.com\nk12insight.com\n"
  "k5a.io\nkaching.eu.com\nkaiu-marketing.com\nkaizenplatform.net\nkakao.com\nkakaocdn.net\nkaltura.com\n"
  "kantar.com\nkapa.ai\nkaptcha.com\nkargo.com\nkarte-edge.io\nkarte.io\nkcc0.com\nketchcdn.com\nkeytiles.com\n"
  "keywee.co\nkibibe.com\nkickfire.com\nkidsafe.com\nkimberlite.io\nkindredext.net\nkinklux.com\nkissmetrics.io\n"
  "kl-youniverse.com\nklarinsights.net\nklarnaevt.com\nklaviyo.com\nklear.com\nkleecks-stats.com\n"
  "klkmdsync.site\nklonenorm.com\nkmsmep.com\nknet.cn\nknotch.com\nknotch.it\nkntxy.com\nkoddi.com\n"
  "kombinat.digital\nkomdigi.go.id\nkoxuwurutihugi.com\nkqnoczl.com\nkrakenoptimize.com\nkrushmedia.com\n"
  "ksapisrv.com\nksord.com\nkts.fox\nktxlytics.io\nkueezrtb.com\nkueezssp.com\nkurnhiafb.in\nkwai-pro.com\n"
  "kwai.net\nkwanzoo.com\nkwikmotion.com\nlabadena.com\nlacenocturne.com\nladsp.com\nladsp.jp\nlahscedteo.in\n"
  "lakesecure.com\nlatehush.com\nlatinon.com\nleadid.com\nleadintel.io\nleadlab.click\nleadplace.fr\n"
  "leadplan.ru\nleadsrx.com\nleady.com\nledl.net\nlemlist.com\nlemmadigital.com\nlemmatechnologies.com\n"
  "lemonpi.io\nlendingtree.com\nletras.mus.br\nletslinc.com\nletsporn.com\nletterrecoveryunplanted.com\n"
  "lfeeder.com\nlhmos.com\nliadm.com\nlibraryfacts.com\nlicdn.com\nlickora.com\nliftdsp.com\n"
  "lightboxapi.azurewebsites.net\nlijit.com\nlikeshop.me\nlikr.com.tw\nline.me\nlinkby.com\nlinkconnector.com\n"
  "linkedin.cn\nlinkedin.com\nlinkssp.ru\nlinksynergy.com\nlinktr.ee\nlinternaute.fr\nliquidus.net\n"
  "listrakbi.com\nlitix.io\nlitv.tv\nlivechat-files.com\nlivedoor.com\nlivedoor.jp\nlivedoor.net\n"
  "livejasmin.com\nlivemarketshoppers.com\nlivemediahost.com\nlivestt.co\nlivetex.me\nlivetex.ru\nlivex.ai\n"
  "ljbwzlmlzzyky.top\nlmadps.jp\nlndata.com\nlnearn.com\nlngtd.com\nloadercdn.net\nlocker2.com\nlogger.co.kr\n"
  "loggly.com\nlogly.co.jp\nloopme.com\nloopme.me\nloopwidget.com\nlostwaxlab.com\nlotlinx.com\nlotus-dsp.ru\n"
  "lr-digital.de\nluckyorange.com\nluigisbox.com\nlunamedia.live\nlunamon.net\nluponmedia.com\nlura.live\n"
  "lushpalace.com\nluugy.com\nluxcdn.com\nluxnet.io\nluxnet.ua\nlwadm.com\nlytics.io\nm10s.io\nm6r.eu\n"
  "macromill.com\nmadington.io\nmadurird.com\nmaestra.io\nmagazines.com\nmagnetmail.net\nmagsrv.com\nmail.ru\n"
  "mailkit.eu\nmaillist-manage.eu\nmainetodaymedia.com\nmainroll.com\nmakehook.ws\nmanalyticshub.com\n"
  "mantis-intelligence.com\nmapixl.com\nmaptiler.com\nmarcus.com\nmarfeel.com\nmarinsm.com\n"
  "marketingcloudfx.com\nmarketiq.com\nmarketlinc.com\nmarktplaats.net\nmarphezis.com\nmarquiz.ru\nmaru-cdn.com\n"
  "marzaent.com\nmassariuscdn.com\nmasterworks.digital\nmateti.net\nmatheranalytics.com\nmathilde-ads.com\n"
  "mathtag.com\nmatomo.cloud\nmavrtracktor.com\nmaxfullad.com\nmaxmind.com\nmayzaent.com\nmaze.co\nmb-srv.com\n"
  "mbdippex.com\nmbidstorage.com\nmcclatchydc.com\nmci1.co.kr\nmcizas.com\nmcpuwpsh.com\nmczbf.com\n"
  "measureadv.com\nmedia-lab.ai\nmedia.net\nmedia6degrees.com\nmediaad.org\nmediacategory.com\nmediacorp.sg\n"
  "mediadash.ru\nmediadelivery.net\nmediafuse.com\nmediago.io\nmediagotechnology.com\nmediamathrdrt.com\n"
  "mediamixer.co.kr\nmediaplex.com\nmediarithmics.com\nmediasquare.fr\nmediatoday.ru\nmediav.com\nmediavine.com\n"
  "mediavitrina.ru\nmediawallahscript.com\nmediaworks.hu\nmedietall.no\nmedium.com\nmedtargetsystem.com\n"
  "megagroup.ru\nmegasportcasino.com\nmejewusodovuca.com\nmeli.com\nmelia.com\nmembrana.media\nmercadolibre.com\n"
  "mercadopago.com\nmercari.com\nmerequartz.com\nmeritpages.com\nmessagebird.com\nmeteoblue.com\nmeteofor.com\n"
  "metricswpsh.com\nmetrika-informer.com\nmetrike.com.br\nmetrix.az\nmetv.com\nmewcdn.online\nmfadsrvr.com\n"
  "mfilterit.net\nmfk-network.com\nmg2insights.com\nmgaru.dev\nmgid.com\nmi.com\nmiaozhen.com\nmiceonme.com\n"
  "micpn.com\nmicroad.jp\nmile.so\nmindbehind.com\nmindbox.ru\nmindtrip.ai\nmintegral.com\nminute-ly.com\n"
  "minute.ly\nmiqanfobx.in\nmirtesen.ru\nmisitemgr.com\nmissena.io\nmixadvert.com\nmixpanel.com\nmixpo.com\n"
  "miyuki-web.net\nmktoresp.com\nml-api.io\nml314.com\nmman.kr\nmmapiws.com\nmmcdn.com\nmmonline.io\nmmstat.com\n"
  "mmvideocdn.com\nmnaspm.com\nmncportal.id\nmobilefuse.com\nmobilewallet.cards\nmobkoi.com\nmobon.net\n"
  "mobtop.com\nmodoro360.com\nmodusygunaciro.com\nmoe.video\nmoengage.com\nmoleculeservices.net\nmoloco.com\n"
  "monacobeatles.com\nmonetate.net\nmonetixads.com\nmoneyoyo.org\nmonsido.com\nmonsoonlassi.com\n"
  "monsterjokes.com\nmonu.delivery\nmookie1.com\nmoonlighthathel.org\nmoonvelin.com\nmoorshoes.com\nmos.ru\n"
  "motu-teamblue.services\nmountain.com\nmouseflow.com\nmovavi.com\nmoviead55.ru\nmovingimage.com\n"
  "mparticle.com\nmpc-prod-21-1053047382554.us-central1.run.app\nmpc-prod-24-s6uit34pua-uw.a.run.app\n"
  "mpc-prod-27-s6uit34pua-uk.a.run.app\nmpeasylink.com\nmpio.io\nmplat-ppcprotect.com\nmpod.ch\nmpsuadv.ru\n"
  "mql5.com\nmrf.io\nmrkhub.com\nmrktmtrcs.net\nmtgroup.kr\nmts.ru\nmultstorage.com\nmwammijum.in\nmxptint.net\n"
  "mxradon.com\nmyavlive.com\nmygaru.com\nmyibtimes.com\nmypinata.cloud\nmypurecloud.com\nmypurecloud.com.au\n"
  "mypurecloud.de\nmysecurecloudhost.com\nmysynchrony.com\nmythad.com\nmytopf.com\nn10.xyz\nnabojo.xyz\n"
  "najva.com\nnakanohito.jp\nnamastedharma.com\nnamecheap.com\nnanda.vn\nnaos.ink\nnappyonsetstiffness.com\n"
  "narrativ.com\nnarrative.io\nnate.com\nnativendo.de\nnaughtra.com\nnavattic.com\nnavdmp.com\nnaver.com\n"
  "naverads.com\nnavyrecentuproot.com\nnbcuas.com\nnc0.co\nnelioabtesting.com\nnemedia.codes\nneo7x.com\n"
  "neodatagroup.com\nnetaddiction.tech\nnetinsight.co.kr\nnetnatives.com\nnew-programmatic.com\nnewrelic.com\n"
  "newsbreak.com\nnewscgp.com\nnewshunter.com\nnewsix.site\nnewsquestdigital.co.uk\nnewsroom.bi\nnewtail.com.br\n"
  "nexinsight.com.ua\nnextdoor.com\nnextmillmedia.com\nnexverse.ai\nnexx360.io\nnhnace.com\nnielsen.com\n"
  "nineanalytics.io\nninetailed.co\nninthdecimal.com\nnitropay.com\nnmo-ep.nl\nnmrodam.com\nnodals.io\n"
  "nodeviro.com\nnofraud.com\nnoibu.com\nnoirpeach.com\nnominaltechno.com\nnordicdataresources.net\n"
  "nosierteens.com\nnotifyvisitors.com\nnotix.io\nnoxiaohao.com\nnoxlust.com\nnr-data.net\nnrich.ai\n"
  "nsaudience.pl\nnsureapi.com\nnt.technology\nntesgsght.com\nntvpforever.com\nnuance.com\nnucmhydicaw.in\n"
  "nudeopal.com\nnudeprism.com\nnui.media\nnxt-psh.com\nnyhizyjybawozi.com\nnytrng.com\noblush.com\n"
  "ockrkyarvmuc.in\nocmhood.com\nocmthood.com\nocto25.me\noctopuspop.com\noctotracking.com\noddsserve.com\n"
  "odi6.online\nodqghulazoz.in\nofgreencolumn.com\nohmy.bid\nojrq.net\nok.ru\nokcoin.com\nolnl.net\nom-meta.com\n"
  "omappapi.com\nomegatheme.com\nomgrmn.tw\nomguk.com\nomni-dex.io\nomniconvert.com\nomnidesk.ru\n"
  "omnisegment.com\nomnitagjs.com\nomtrdc.net\nonaudience.com\noncehuman.game\nonclckinp.com\nonclckpop.com\n"
  "onclmng.com\noneadtag.com\nonechat.dev\nonef.pro\nonefootball.com\nonelink.me\nonescreen.ai\nonesdata.com\n"
  "onesignal.com\nonet.pl\nonetag-sys.com\nonetarget.ru\nonevision.com.tw\nonezapp.com\nonline-metrix.net\n"
  "onthe.io\nonyxafter.com\nopamarketplace.com\nopecloud.com\nopen-adsyield.com\nopenai.com\nopenfpcdn.io\n"
  "openssp.ru\nopenweb.bid\nopenweb.com\nopenwebmp.com\nopenwidget.com\nopenx.net\nopera.com\n"
  "operationchicken.com\nopinary.com\nopoxv.com\noppa.media\nops.co\noptable.co\noptibase.io\noptidigital.com\n"
  "optimizely.com\noptimonk.com\noptvz.com\noracleinfinity.io\norangeclickmedia.com\norbsrv.com\noriol.pro\n"
  "ortb.net\nosano.com\notclick-adv.ru\notm-r.com\nottadvisors.com\notto.de\nourdream.ai\nourmediashop.com\n"
  "outbrain.com\noutbrainimg.com\noutcomes.net\nouterbloom.com\noval.id\noverjoyedbicycle.com\noverwolf.com\n"
  "owneriq.net\nownpage.fr\nowox.com\np24.hu\np7cloud.net\npa-cd.com\npacplatform.net\npacvue.com\npages02.net\n"
  "pages03.net\npagesense.io\npagorwzigarf.in\npangle-ads.com\npangleglobal.com\npanxo-sys.com\npardot.com\n"
  "parsely.com\npartnerz.ai\npatpkutfij.in\npbbl.co\npbsadverxo.com\npbstck.com\npbxai.com\npdscrb.com\n"
  "peachhush.com\npeachparlour.com\npeachreel.com\npecannerous.com\npecantinglytripod.com\npeer-39.com\n"
  "pemsrv.com\npenguin888.xyz\npeoplebrain.net\npercycle.com\nperfdrive.com\nperformax.cz\nperformoo.com\n"
  "permutive.app\npermutive.com\npetatebors.com\npexels.com\npgammedia.com\npgamrtb.com\npgs.io\nphbscr.com\n"
  "phoenix-widget.com\nphonandroid.com\nphotorank.me\nphywi.org\npickrr.com\npingbp.com\npinklion.io\n"
  "pinterest.com\npippio.com\npiwik.pro\npixad.com.tr\npixfuture.com\npixlee.co\npixlee.com\nplaced.com\n"
  "playdigo.com\nplayground.xyz\nplaystream.media\nplaywire.com\nplesk.com\nplsgotoasg.com\nplushcine.com\n"
  "plushcinema.com\nplushcinfafema.com\npm-serv.co\npm-srv.co\npmbmonetize.live\npmweb.com.br\npndoms.com\n"
  "podscribe.com\npointmediatracker.com\npolaris.me\npolskapress.pl\npolymarket.com\npopin.cc\npopulartooth.com\n"
  "popupmaker.com\npornlist.tv\nportal101.cn\npositive-ads.com\npost-view.com\npostaffiliatepro.com\n"
  "posthog.com\npostindustria.com\npostmedia.app\npostrelease.com\npostscript.io\npowerad.ai\npowerapps.com\n"
  "powerreviews.com\npowerrobotflower.com\npowerstarsbuilding.com\nprandolisto.com\nprdredir.com\n"
  "prebidcache.com\nprebidserver24.azurewebsites.net\nprebrid.tv\nprefixbox.com\npremiumads.com.br\n"
  "prensaiberica.es\npresage.io\npresentdust.com\nprimecaster.net\nprimis.tech\nprivacy-center.org\nprivy.io\n"
  "prnewswire.com\npro-market.net\nprod-dfm-proxy-connext.azurewebsites.net\n"
  "prod-forum-proxy-connext.azurewebsites.net\nprod-masthead-proxy-connext.azurewebsites.net\nprodmp.ru\n"
  "prodregistryv2.org\nproducthunt.com\nprogramattik.com\nprogrammatica.com\nprogrammaticx.ai\n"
  "project1service.com\npromolayer.io\npropensity-abm.com\npropensity.com\nproper.io\nprospectdesk.ai\n"
  "protechts.net\nprotecmedia.com\nprotoroundprince.com\nprovesrc.com\nprtimes.jp\nprynxo.com\npsplugin.com\n"
  "pszn.cz\nptgncdn.com\nptichoolsougn.net\npub.network\npubadx.one\npubfuture-ad.com\npubguru.net\n"
  "pubmatic.com\npubmine.com\npubnation.com\npubperf.com\npubrise.ai\npubtrky.com\npulsehush.com\npunchmedia.ru\n"
  "purechat.com\npush-sdk.com\npushnami.com\npushpushgo.com\npushub.net\npushwoosh.com\npvdpix.com\npx-cdn.net\n"
  "px-cloud.net\npxaction.com\npxchk.net\npxf.io\npxltag.com\npxltgr.com\npyrolust.com\npyrus.com\nq-bid.ru\n"
  "q2s15.com\nq4web.com\nqcloud.com\nqiota.com\nqiyukf.com\nqlitics.com\nqntm.it.com\nqntm.pro\nqntv.io\n"
  "qortex.ai\nqq.com\nqualified.com\nquantarelay.net\nquantcount.com\nquantserve.com\nquantumdex.io\n"
  "quantumgraph.com\nquantummetric.com\nquestionpro.com\nquiq-api.com\nqumucloud.com\nquotiq.ru\nqvdt3feo.com\n"
  "qwerty24.net\nr-ad.ne.jp\nr2b2.cz\nr2b2.io\nraceusid.com\nrageagainstthesoap.com\nrakuten.co.jp\nrakuten.com\n"
  "rambler.ru\nrapidedge.io\nrapidresultsearch.com\nrapidspike.com\nrat.xxx\nraygun.io\nrayjump.com\n"
  "rbstsystems.live\nrcsobjects.it\nrcvlink.com\nrdstation.com.br\nreachdata.live\nrealsrv.com\nrealxgirls.com\n"
  "reamaze.io\nrecapture.io\nreceptivity.io\nreddit.com\nredprn.com\nreebr.com\nreemo-ad.jp\nref-r.com\n"
  "reffection.ru\nrefinery89.com\nreg.ru\nreichelcormier.bid\nrekai.se\nrelaido.jp\nrelap.io\n"
  "relateddigital.com\nrelay.cool\nrelevant-digital.com\nrenamereptiliantrance.com\nrentracks.jp\nreo.dev\n"
  "requestmetrics.com\nresetdigital.co\nresetsrv.com\nreson8.com\nrespond.io\nresponsiveads.com\n"
  "resultsfastfind.com\nretailrocket.ru\nretargetly.com\nretarglow.com\nrevcontent.com\nreviews.io\n"
  "revive-adserver.net\nrevjet.com\nrezync.com\nrfihub.com\nria.ru\nriamiavid.com\nrichaudience.com\nriddle.com\n"
  "ringcentral.com\nringieraxelspringer.tech\nriotgames.com\nriskified.com\nrkdms.com\nrkv1.com\nrlcdn.com\n"
  "rlets.com\nrmbl.ws\nrmhfrtnd.com\nrmishe.com\nrmzsglng.com\nrndskittytor.com\nrnengage.com\nrobbyporn.com\n"
  "robee.tech\nroddtenible.com\nroeye.com\nroimediaconsultants.com\nroivenue.com\nrokt-api.com\nrokt.com\n"
  "ronracepub.com\nroof14.com\nrougthatsidhe.org\nroundprincemusic.com\nroundprincethere.com\nroute-fifty.com\n"
  "routr.link\nrpctrk.com\nrqtrk.eu\nrtactivate.com\nrtb-oveeo.com\nrtb-stack.com\nrtb-stellormedia.com\nrtb.mx\n"
  "rtbadserv.com\nrtbscale.com\nrtbsuperhub.com\nrtbsystem.com\nrtbwave.com\nrtbwise.com\nrtgsystemsync.com\n"
  "rtmark.net\nrubiconproject.com\nrubyblu.com\nrubynocturne.com\nrudo.video\nrugfrfji.win\nrulive.ru\n"
  "rum.hlx.page\nrumble.com\nrumbleapp.gg\nrumt-sg.com\nrumt-us.com\nrumt-zh.com\nrunative-syndicate.com\n"
  "russismvarsha.com\nrutarget.ru\nrutube.ru\nrvapps.io\ns-onetag.com\ns2517.com\ns3xified.com\ns4p.jp\n"
  "saaas.com\nsaambaa.com\nsaasexch.com\nsabavision.com\nsadbaguette.com\nsafe-installation.com\nsafeopt.com\n"
  "salecycle.com\nsales-ninja.me\nsalesforce-sites.com\nsalesforce.com\nsalesloft.com\nsalesmanago.com\n"
  "salesmanago.pl\nsalesmartly.com\nsamba.tv\nsamplicio.us\nsamsung.com\nsankei-digital.co.jp\nsape.ru\n"
  "sardine.ai\nsascdn.com\nsatyrra.com\nsawneboenolic.com\nsber.ru\nsberbank.ru\nsbermarketing.ru\nsbrf.ru\n"
  "sc-static.net\nscalibur.io\nscarabresearch.com\nscaredslip.com\nscatec.io\nschwab.com\nscienceconnect.io\n"
  "scoota.co\nscorecardresearch.com\nscrippsdigital.com\nscriptintel.io\nscupio.com\nsdapi.io\nsddan.com\n"
  "searchhub.io\nsearchiq.co\nsearchresultsworld.com\nseaskypro.com\nsecureaddisplay.com\nsecuredvisit.com\n"
  "secureprivacy.ai\nsecurityannex.net\nsecuritymetrics.com\nsecuritytrfx.com\nseedtag.com\nseel.com\n"
  "seenthis.se\nsegmel.com\nsegment.com\nsegmentstream.com\nsegmetrics.io\nsegreencolumn.com\nselectmedia.asia\n"
  "sellwild.com\nsemasio.net\nsendsay.ru\nsendtonews.com\nsensic.net\nsensorsdata.cn\nsentinelpro.com\n"
  "sentry.io\nsenzoriq.com\nseondf.com\nsequel.io\nseroundprince.com\nservebom.com\nservedbyadbutler.com\n"
  "servedxk.com\nservenobid.com\nserverbid.com\nservicebell.com\nserving-sys.ru\nsetupad.io\nsetupad.net\n"
  "sex4tokens.com\nsexad.net\nsexcash.com\nsexchatters.com\nsexfortokens.com\nsexlist.tv\nsextankmen.org\n"
  "sexvid.xxx\nseznam.cz\nseznamdiskuze.cz\nsf-insights.io\nshakingtacklingunpeeled.com\nshallspark.com\n"
  "sharafdg.com\nshareaholic.com\nshareasale.com\nsharechat.com\nsharethis.com\nsharethrough.com\nsharethru.com\n"
  "shb-sync.com\nshdid.me\nshgcdn3.com\nshiftdigitalapps.io\nshigotech.io\nshinobi.jp\nshinystat.com\n"
  "shinystat.it\nshiprocket.in\nshop.app\nshop.pe\nshopdirect.com\nshopfully.com\nshujupie.com\nsided.co\n"
  "sierra.chat\nsift.com\nsiftscience.com\nsignalfx.com\nsignifyd.com\nsilkafter.com\nsilktide.com\n"
  "silvermob.com\nsimpleanalyticscdn.com\nsimpli.fi\nsimurg.app\nsinclairstoryline.com\nsingular.net\n"
  "sinparty.com\nsite.com\nsite24x7rum.com\nsite24x7rum.eu\nsiteblindado.com\nsiteimproveanalytics.io\n"
  "sitejabber.com\nsitelock.com\nsitelytics.tech\nsitemana.com\nsitescout.com\nsjv.io\nskcrtxr.com\n"
  "skplanet.com\nsky.it\nsleeknote.com\nslgnt.eu\nslickstream.com\nsmaato.net\nsmadex.com\nsmart-bdash.com\n"
  "smart-digital-solutions.io\nsmart-id.ca\nsmartadserver.com\nsmartcallback.ru\nsmartclip.net\n"
  "smartcustomer.com\nsmartfloralab.com\nsmarthint.co\nsmartnews-ads.com\nsmartocto.com\nsmartrecognition.com\n"
  "smartytech.io\nsmartytouch.co\nsmct.co\nsmct.io\nsmi2.net\nsmi2.ru\nsmilewanted.com\nsmn.rs\nsmooch.io\n"
  "smrtads.com\nsnackly.co\nsnapchat.com\nsnapwidget.com\nsnigelweb.com\nsnitcher.com\nsnplow.net\nsnrbox.com\n"
  "snsrsv.com\nsnssdk.com\nsnuffilm.com\nso.com\nsobot.com\nsocdm.com\nsocialdisplay.com\nsocialsend.net\n"
  "soflopxl.com\nsoftbank.jp\nsojern.com\nsolarwinds.com\nsolera.com\nsonobi.com\nsophi.io\nsorynna.com\n"
  "soundcloud.com\nsoundestlink.com\nsources.network\nsovrn.com\nsp-gn.com\nsp-trk.com\nspamkill.dev\nspara.co\n"
  "sparkle0.com\nsparkloop.app\nsparrow.ru\nsparteo.com\nspeakol.com\nspeedcurve.com\nspeee-ad.jp\n"
  "spellknight.com\nsphlabs.com\nspielsbeni.com\nspindl.link\nspiny.ai\nsplit.io\nspolecznosci.net\n"
  "sportradar.com\nsportradarserving.com\nspotify.com\nspotim.market\nspoutroserve.com\nsppopups.com\nsprig.com\n"
  "springserve.com\nsprocket.bz\nspst1.com\nsputniknews.com\nsrf.ch\nsriracha.site\nsrv224.com\nsrvmath.com\n"
  "srvsynd.com\nssm.codes\nsso-fh.com\nstackadapt.com\nstacksocial.com\nstackup-ai.com\nstape.ai\nstape.biz\n"
  "stape.ca\nstape.cc\nstape.co\nstape.gl\nstape.io\nstape.ma\nstape.net\nstape.pw\nstape.st\nstape.us\n"
  "stape.vip\nstarsbuildingweb.com\nstartappnetwork.com\nstat.media\nstatad.ru\nstatcounter.com\n"
  "static-segmentpool.com\nstatmedia.ru\nstatsig.com\nstatsigapi.net\nstay22.com\nstbid.ru\nsteelhousemedia.com\n"
  "stellarlabs.ai\nstickyadstv.com\nstnvideo.com\nstoic-media.com\nstorycards.co\nstorygize.net\nstreamrail.com\n"
  "stripchat.com\nstripchat.global\nstripchat.webcam\nstripchatgirls.com\nstripchats.io\nstrp.chat\n"
  "ststandard.com\nsttsmntz.ru\nstupsouchig.com\nstx-track.com\nstyleaffinity.com\nstylitics.com\nstytch.com\n"
  "sugarcams.com\nsumologic.com\nsumome.com\nsundaysky.com\nsunmedia.tv\nsuntcontent.se\nsupechcopa.com\n"
  "superchat.live\nsuperchatlive.com\nsupplyframe.com\nsuprion.ru\nsurfcountor.com\nsurveygizmo.com\n"
  "survicate.com\nsvk-native.ru\nsvtrd.com\nswaven.com\nsyftdata.com\nsync-service.net\nsyncbm.com\n"
  "syncingbridge.com\nsyrenis.com\nsyteapi.com\nsznplayer.cz\nt-idr.com\nt.co\nt13.io\ntaboola-display.com\n"
  "taboola.com\ntadex.id\ntagdelivery.com\ntagembed.com\ntaghike.com\ntagon.co\ntailtarget.com\ntailwindcss.com\n"
  "taiwanmedia.org\ntakingbackjuly.com\ntalkable.com\ntalkdeskapp.com\ntamgrt.com\ntandeminspector.com\n"
  "tangooserver.com\ntaobao.com\ntapad.com\ntapioni.com\ntapnative.com\ntappx.com\ntaptapnetworks.com\n"
  "targetads.io\ntavoos.net\ntblcontent.com\ntcdwm.com\ntctm.co\ntds.bid\ntealiumiq.com\ntebrand.asia\n"
  "techdsp.ru\ntechhub.co.kr\ntechlab-cdn.com\ntechnologyadvice.com\ntechnolutions.net\ntechnoratimedia.com\n"
  "techtarget.com\nteepublic.com\ntelkomsel.com\ntemu.com\ntend-table.com\ntenmax.io\ntenor.com\n"
  "terminus.services\ntermly.io\nterrific-live-polls.web.app\ntesseradigital.com\nthe-ozone-project.com\n"
  "theads.io\ntheadx.com\ntheagenticx.ai\nthebestpaints.com\nthecas.xyz\ntheconversation.com\nthedd.online\n"
  "theetheks.com\nthefitville.com\nthehotelsnetwork.com\nthenai.org\nthenewsbox.net\nthepointyspritesclub.com\n"
  "theweathernetwork.com\nthisgreencolumn.com\nthisisdax.com\nthreads.com\nthrtle.com\nthtrck.com\n"
  "thunderhead.com\ntickaroo.com\ntidaltv.com\ntiktok.com\ntiktokv.us\ntiktokw.us\ntildaapi.com\ntingot.com\n"
  "tingyun.com\ntinkoff.ru\ntinuiti.com\ntinystory.xyz\ntk0x1.com\ntldw.me\ntmadsrv.com\ntncid.app\n"
  "tns-counter.ru\ntoadmash.net\ntoast.com\ntobsnssdk.com\ntogreencolumn.com\ntokopedia.com\n"
  "tolstoycomments.com\ntomi.ai\ntomlldahehun.org\ntonemedia.com\ntop.ge\ntop100.ru\ntoss.im\n"
  "tostarsbuilding.com\ntoutiao.com\ntp88trk.com\ntpcserve.com\ntpdads.com\ntpmadsrv.com\ntpmn.co.kr\ntpmn.io\n"
  "tqanalytics.cc\ntrackedweb.net\ntrackingplan.com\ntracookiepixel.xyz\ntradedoubler.com\ntradehouse.media\n"
  "tradingview-widget.com\ntraffaret.com\ntrafficbass.com\ntrafficdok.com\ntrafficguard.ai\ntraffichaus.com\n"
  "trafficjunky.com\ntraffmovie.com\ntrafmag.com\ntranscend.io\ntransparentedge.io\ntraumatictrash.com\n"
  "travelaudience.com\ntraversedlp.com\ntrck.house\ntreasuredata.com\ntremorhub.com\ntrendbuzz.to\n"
  "trendemon.com\ntrendmd.com\ntrialhd.com\ntribl.io\ntrickyrock.com\ntriptease.io\ntrkn.us\ntrkwwtarget.com\n"
  "trmwidget.eu\ntrs.cn\ntruculentrate.com\ntruefitcorp.com\ntruehits.in.th\ntrueleadid.com\ntruoptik.com\n"
  "trustberrie.com\ntrustcommander.net\ntrustdecision.com\ntrustedform.com\ntrustedsite.com\ntrustedstack.com\n"
  "trustmary.io\ntrustpielote.com\ntrusttraff.com\ntrustx.org\ntruthsocial.com\ntruvidplayer.com\ntrvdp.com\n"
  "trygravity.ai\ntscprts.com\ntsdtocl.com\ntsyndicate.com\ntubexazimebeze.com\ntunefindforfans.com\n"
  "turbotargeting.io\nturn.com\ntvp.tv\ntvpage.com\ntvpixel.com\ntvs-pix.com\ntvspix.com\ntvsquared.com\n"
  "twiago.com\ntwinrdengine.com\ntwitch.tv\ntwitchcdn.net\ntwitter.com\ntynt.com\ntypekit.net\nubembed.com\n"
  "udesk.cn\nudmserve.net\nudzpel.com\nuidsync.net\nujet.co\nukankingwithea.com\nulinq.asia\nulogin.ru\n"
  "ultraomelette.com\numa.media\nun.org\nunblockia.com\nunboundcrm.com\nunbxd.io\nunbxdapi.com\nuncn.jp\n"
  "uncocleypercha.com\nundertone.com\nunfrizzpacinko.com\nunian.net\nunibuddy.co\nunidadeditorial.es\n"
  "unisender.com\nunivtec.com\nunoadsrv.com\nunrulymedia.com\nuol.com.br\nupravel.com\nupremium.asia\n"
  "upscale.digital\nupscore.com\nupsellit.com\nupskittyan.com\nuptrendsdata.com\nuralweb.ru\nurekamedia.com\n"
  "us-central1-adsmovil-data-providers.cloudfunctions.net\nusabilla.com\nusablenet.com\n"
  "usatodaynetworkservice.com\nusbank.com\nusbrowserspeed.com\nusefathom.com\nuser.com\nuserback.io\n"
  "usergram.info\nuserled.io\nuserreport.com\nuservoice.com\nusonar.jp\nusrpubtrk.com\nussp.io\nust-ad.com\n"
  "utiq-aws.net\nutraff.com\nuuidksinc.net\nuxfeedback.ru\nuxtweak.com\nvak345.com\nvaluad.io\n"
  "valuecommerce.com\nvbqrzzrzazaew.top\nvdo.ai\nvector.co\nvelocityweather.com\nvelournight.com\n"
  "velvetcine.com\nvenatusmedia.com\nvenlust.com\nvenusafter.com\nveonadx.com\nvercel-insights.com\n"
  "vertigovitalitywieldable.com\nvfgta.com\nviacom.tech\nviadata.store\nviads.com\nviavarejo.com.br\nvibe.co\n"
  "vic-m.co\nvidazoo.com\nvidcrunch.com\nvideoamp.com\nvideobaba.xyz\nvideonow.ru\nvideostep.com\nvidey.co\n"
  "vidgyor.com\nvidio.com\nvidoomy.com\nvidora.com\nvidverto.io\nvidzflow.com\nviewdeos.com\nvigo.one\n"
  "vigo.tech\nviously.com\nviqeo.tv\nviragocosech.com\nviralize.tv\nvirginmedia.co.uk\nvirgul.com\n"
  "virtuoussoftware.com\nvisilabs.net\nvisitor-analytics.io\nvisitorqueue.com\nvistarsagency.com\n"
  "visually-io.com\nvisualstudio.com\nvisualwebsiteoptimizer.com\nvisx.net\nviverse.com\nvivodemisrentas.net\n"
  "vk-portal.net\nvk.com\nvk.ru\nvkvideo.ru\nvlstream.net\nvm5apis.com\nvoiceflow.com\nvoipbuster.com\n"
  "voisetech.com\nvolceapplog.com\nvolces.com\nvoltaxam.com\nvoxexchange.io\nvoxus.tv\nvqserve.com\nvrtcal.com\n"
  "vsnt.net\nvtex.com\nvtrk-auc86.com\nvuukle.com\nvuukle.net\nw4m.rs\nw55c.net\nwakuhyfeserucu.com\n"
  "walletconnect.org\nwallkit.net\nwalls.io\nwalmart.com\nwaqool.com\nwayfair.com\nwayin.com\nwcfbc.net\n"
  "webantenna.info\nwebengage.co\nwebengage.com\nwebeyez.com\nwebfxcapi.com\nweborama-tech.ru\nweborama.fr\n"
  "webstats1.com\nwebterren.com\nwebtrafficsource.com\nwebtrekk.net\nwebtrends-optimize.com\nwebvisor.org\n"
  "webvitalize.io\nweekli.de\nweglot.com\nweibo.com\nweiling.cn\nwemass.com\nwepowerconnections.com\n"
  "wewomedia.com\nwheelroot.com\nwhireclogomod.com\nwhitesaas.com\nwhitetrafsa.com\nwhoas.xyz\nwhoisezh.com\n"
  "wholepagecache.com\nwicjkpage.casa\nwickedra.com\nwiddimo.com\nwiderplanet.com\nwidgetbot.io\nwigongrti.in\n"
  "winding-hurt.com\nwingify.net\nwingsmob.com\nwipe.de\nwisepops.com\nwisepops.net\nwithflowersea.com\n"
  "wizaly.com\nwknd.ai\nwolf-327b.com\nwomtp.com\nwondershare.cc\nwondershare.com\nwoopra.com\nwoorank.com\n"
  "worldshopping.global\nworldshopping.jp\nwp.com\nwp.pl\nwpmudev.com\nwptcd.com\nwt-eu02.net\nwtg-ads.com\n"
  "wugroansaghadry.com\nwurflcloud.com\nwwads.cn\nwysistat.com\nx-elephant.com\nx.com\nxad.com\nxansrv.com\n"
  "xclick.app\nxdeep.space\nxham.live\nxhamster.com\nxhamsterlive.com\nxhamsterlive.info\nxhamsterlive.stream\n"
  "xhlive.cam\nxhlive.org\nxhlive.stream\nxhupcewu.in\nxing.com\nxintaicz.cn\nxiti.com\nxlink3.com\n"
  "xlivesex.com\nxlivrdr.com\nxn--pckua2a7gp15o89zb.com\nxpln.tech\nxplosion.de\nxtremepush.com\nya.ru\n"
  "yadro.ru\nyads.tech\nyagro29.farm\nyahoo.co.jp\nyahoo.com\nyandex.com\nyandex.md\nyandex.net\nyandex.ru\n"
  "yango.com\nycyd123.com\nyektanet.com\nyellow.ai\nyellowblue.io\nyeuketqua.net\nyext-pixel.com\nyext.com\n"
  "yextevents.com\nyieldlab.net\nyieldlove-ad-serving.net\nyieldmo.com\nyieldoptimizer.com\nymmobi.com\nyobi.ai\n"
  "yomedia.vn\nyotpoapi.com\nyottaa-network.net\nyottaa-prod.com\nyougreencolumn.com\nyouvisit.com\nyrxtam.com\n"
  "yumpu.com\nyunaq.com\nzaius.com\nzalo.me\nzapier.app\nzdbb.net\nzemanta.com\nzenimpact.io\nzentotem.net\n"
  "zeotap.com\nzergnet.com\nzero.kz\nzerodayromance.com\nzeropartyforms.com\nzeststack.com\nzetacx.net\n"
  "zg-api.com\nzijieapi.com\nzineone.com\nzip.co\nzipthelake.com\nzjptg.com\nzline0.com\nzlink0.com\nzlink7.com\n"
  "zlinkp.com\nzlinkt.com\nzmaticoo.com\nzoho.in\nzohopublic.ca\nzohopublic.in\nzohostratus.in\nzonos.com\n"
  "zoominfo.com\nzprk.io\nzucks.net\nzxyvrtd.com\n";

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

static void settings_load(App *app) {
  app->settings = (Settings){g_strdup("ddg"), g_strdup("about:blank"),
                             TRUE, TRUE, TRUE, TRUE, TRUE};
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
        } else if (g_strcmp0(key, "block") == 0)
          app->settings.block = cfg_bool(val, app->settings.block);
        else if (g_strcmp0(key, "httpsfirst") == 0)
          app->settings.httpsfirst = cfg_bool(val, app->settings.httpsfirst);
        else if (g_strcmp0(key, "crosssite") == 0)
          app->settings.crosssite = cfg_bool(val, app->settings.crosssite);
        else if (g_strcmp0(key, "restore") == 0)
          app->settings.restore = cfg_bool(val, app->settings.restore);
        else if (g_strcmp0(key, "updatefilters") == 0)
          app->settings.updatefilters = cfg_bool(val, app->settings.updatefilters);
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
    fprintf(f, "search=%s\nhome=%s\nblock=%d\nhttpsfirst=%d\ncrosssite=%d\n"
                "restore=%d\nupdatefilters=%d\n",
            search, home, app->settings.block, app->settings.httpsfirst,
            app->settings.crosssite, app->settings.restore,
            app->settings.updatefilters);
    g_free(search);
    g_free(home);
    fclose(f);
  }
  g_free(path);
}

static void set_status(App *app, const char *msg) {
  gtk_label_set_text(GTK_LABEL(app->status), msg ? msg : "");
}

/* Turn what was typed into a URL, a search, or an HTTPS-first bare domain. */
static char *address_to_uri(App *app, const char *text) {
  while (*text == ' ') text++;
  if (!*text) return NULL;
  if (strstr(text, "://") || g_str_has_prefix(text, "about:")) return g_strdup(text);
  if (!strchr(text, ' ') && strchr(text, '.'))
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
  char *rx = g_strconcat("(?:^|\\.)", rx_host, "(?:[/:?#]|$)", NULL);
  rule_regex(json, rx, NULL, except, NULL);
  g_free(rx);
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

static void select_tab(App *app, Tab *tab) {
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
    char *label = g_strdup_printf("%s  —  %s", a, b);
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

typedef struct {
  App *app;
  GtkWidget *win, *provider, *custom, *home;
  GtkWidget *block, *httpsfirst, *crosssite, *restore, *updatefilters;
} SettingsUi;

static const char *PROVIDERS[] = {"ddg", "google", "bing", "brave", "custom"};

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
  app->settings.block = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->block));
  app->settings.httpsfirst = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->httpsfirst));
  app->settings.crosssite = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->crosssite));
  app->settings.restore = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->restore));
  app->settings.updatefilters = gtk_check_button_get_active(GTK_CHECK_BUTTON(ui->updatefilters));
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

static void settings_dialog(App *app) {
  SettingsUi *ui = g_new0(SettingsUi, 1);
  ui->app = app;
  ui->win = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(ui->win), "Quiet settings");
  gtk_window_set_transient_for(GTK_WINDOW(ui->win), GTK_WINDOW(app->window));
  gtk_window_set_default_size(GTK_WINDOW(ui->win), 420, -1);
  g_signal_connect(ui->win, "destroy", G_CALLBACK(settings_ui_free), ui);

  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_margin_start(box, 12);
  gtk_widget_set_margin_end(box, 12);
  gtk_widget_set_margin_top(box, 12);
  gtk_widget_set_margin_bottom(box, 12);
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
  GtkWidget *ok = gtk_button_new_with_label("Save");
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
  else if (!g_strcmp0(name, "settings")) settings_dialog(app);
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
  app->closed = g_ptr_array_new();
  settings_load(app);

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
  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), app->list);
  gtk_widget_set_size_request(scroll, 200, -1);
  app->stack = gtk_stack_new();
  gtk_widget_set_hexpand(app->stack, TRUE);
  GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_paned_set_start_child(GTK_PANED(paned), scroll);
  gtk_paned_set_end_child(GTK_PANED(paned), app->stack);
  gtk_paned_set_position(GTK_PANED(paned), 200);
  gtk_window_set_child(GTK_WINDOW(app->window), paned);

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
  };
  for (guint i = 0; i < G_N_ELEMENTS(keys); i++) {
    GSimpleAction *a = g_simple_action_new(keys[i].name, NULL);
    g_signal_connect(a, "activate", G_CALLBACK(on_action), app);
    g_action_map_add_action(G_ACTION_MAP(app->window), G_ACTION(a));
    char *name = g_strdup_printf("win.%s", keys[i].name);
    gtk_application_set_accels_for_action(gapp, name, keys[i].accels);
    g_free(name);
  }

  restore_tabs(app);
  gtk_window_present(GTK_WINDOW(app->window));
  maybe_update_filters(app);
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
