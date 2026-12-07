// Frozen excerpts of real feeds: each channel header and its first episodes,
// byte for byte. Regenerating them changes what the corpus tests pin.

enum FixtureFeeds {
    static let npr = #"""
<?xml version="1.0" encoding="UTF-8"?>
<rss xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd" xmlns:content="http://purl.org/rss/1.0/modules/content/" xmlns:media="http://search.yahoo.com/mrss/" xmlns:podcast="https://podcastindex.org/namespace/1.0" version="2.0">
  <channel>
    <title>Planet Money</title>
    <link>https://www.npr.org/podcasts/510289/planet-money</link>
    <description><![CDATA[Wanna see a trick? Give us any topic and we can tie it back to the economy. At <em>Planet Money</em>, we explore the forces that shape our lives and bring you along for the ride. Don't just understand the economy – understand the world.<br><br><em> Support public media by joining NPR+ at </em><a href="http://plus.npr.org/"target="_blank"   ><em>plus.npr.org</em></a><em>. You’ll get perks for over 25 NPR podcasts, including bonus episodes and sponsor-free listening for Planet Money.</em>]]></description>
    <copyright>Copyright 2015-2026 NPR - For Personal Use Only</copyright>
    <generator>NPR Feed Publish Service v2.5.5</generator>
    <language>en</language>
    <itunes:author>NPR</itunes:author>
    <itunes:block>no</itunes:block>
    <itunes:owner>
      <itunes:email>podcasts@npr.org</itunes:email>
      <itunes:name>NPR</itunes:name>
    </itunes:owner>
    <itunes:category text="Business"/>
    <itunes:category text="News"/>
    <media:thumbnail url="https://media.npr.org/assets/img/2022/10/24/pm_new_tile_2022_wide-209c5671c340a25aa862e8d125b8b93a83b98a1a.jpg?s=5938&amp;c=66&amp;f=jpg" height="3340" width="5938"/>
    <itunes:image href="https://media.npr.org/assets/img/2022/10/24/pm_new_tile_2022_sq-e543deddd0a46a98be481b46e6a72efa6b52236f.jpg?s=1400&amp;c=66&amp;f=jpg"/>
    <itunes:type>episodic</itunes:type>
    <image>
      <url>https://media.npr.org/assets/img/2022/10/24/pm_new_tile_2022_sq-e543deddd0a46a98be481b46e6a72efa6b52236f.jpg?s=1400&amp;c=66&amp;f=jpg</url>
      <title>Planet Money</title>
      <link>https://www.npr.org/podcasts/510289/planet-money</link>
    </image>
    <lastBuildDate>Sat, 05 Dec 2026 19:00:03 +0000</lastBuildDate>
    <media:restriction type="country" relationship="allow">ad ar at au be bg bo br ca ch cl co cr cy cz de dk do ec ee es fi fr gb gr gt hn hu id ie il is it jp li lt lu lv mc mt mx my ni nl no nz pa pe pl pt py ro se sk sv th us uy za</media:restriction>
    <podcast:funding url="https://plus.npr.org/?utm_source=podcast_rss_funding_tag">Support NPR by enrolling in NPR+!</podcast:funding>
    <item>
      <title>How Warren Buffett actually got rich </title>
      <description><![CDATA[Behind the Midwestern aphorisms, and love of Cherry Coke, Warren Buffett was a ruthless capitalist — maybe the most famous one of our age. <br/><br/>Today on the show, we look at three of Buffett’s most influential deals and what they can teach us about the way modern capitalism works. <br/><br/><em>Read: </em><br>Our book: <a href="https://lnk.to/i3AukBdD"target="_blank"   >Planet Money: A Guide to the Economic Forces That Shape Your Life</a> <br>Our weekly longform <a href="https://n.pr/3zrFvUB"target="_blank"   >Planet Money newsletter</a><br>Our weekly <a href="https://www.npr.org/newsletter/indicator"target="_blank"   >Indicator round-up newsletter</a><br/><br/><em>Follow: </em><br><a href="https://n.pr/3FqLuws"target="_blank"   >Instagram</a><br><a href="https://n.pr/3sGZdrq"target="_blank"   >TikTok</a><br><a href="https://lnk.to/iCVDaW3C"target="_blank"   >YouTube</a><br><a href="https://n.pr/3h92GwS"target="_blank"   >Facebook</a><br/><br/><em>Support public media with NPR+ and enjoy perks for over 25 podcasts like this one. This show’s perks include bonus episodes and sponsor-free listening. Learn more at</em><a href="http://plus.npr.org/"target="_blank"   ><em> </em><em>plus.npr.org</em></a><em>.</em><br/><br/><em>This episode of </em>Planet Money<em> was produced by Emma Peaslee. It was edited by Marianne McCune. It was fact checked by Sierra Juarez with help from Vito Emanuel. Alex Goldmark is </em>Planet Money’<em>s executive producer. </em><br/><br/><br><em>Music: NPR Source Audio  - "Bang Bang Bumper Car," "Groovin On Through," and "Razor Blade Disco"</em><br/><br/>See <a href="https://pcm.adswizz.com">pcm.adswizz.com</a> for information about our collection and use of personal data for sponsorship and to manage your podcast sponsorship preferences.<br/><br/><a href="https://www.npr.org/about-npr/179878450/privacy-policy">NPR Privacy Policy</a>]]></description>
      <pubDate>Fri, 04 Dec 2026 22:35:02 +0000</pubDate>
      <guid isPermaLink="false">2ab426e3-9157-494d-b6b7-8718ad0924b6</guid>
      <link>https://www.npr.org/2026/12/04/nx-s1-6065758/warren-buffett-geico-berkshire-hathaway</link>
      <itunes:block>no</itunes:block>
      <itunes:title>How Warren Buffett actually got rich </itunes:title>
      <itunes:image href="https://npr.brightspotcdn.com/dims3/default/strip/false/crop/3000x3000+0+0/resize/3000/quality/66/format/jpg/?url=https%3A%2F%2Fnpr-production-npr.s3.us-east-1.amazonaws.com%2Fbrightspot%2Fff%2F5e%2Fb631cc2f4da19b91384d735c4f2d%2F6035c94b-0b2b-466e-888b-84a5aaaf1a66.jpg"/>
      <media:thumbnail height="720" width="1280" url="https://npr.brightspotcdn.com/dims3/default/strip/false/crop/3377x1900+0+0/resize/1280/quality/66/format/jpg/?url=https%3A%2F%2Fnpr-production-npr.s3.us-east-1.amazonaws.com%2Fbrightspot%2F30%2F2a%2F23b33ee2474982b555e2474fb2b8%2F7dbdaec8-be8a-4b97-ac78-bb955631cf72.png"/>
      <itunes:duration>1218</itunes:duration>
      <itunes:explicit>no</itunes:explicit>
      <itunes:episodeType>full</itunes:episodeType>
      <content:encoded><![CDATA[Behind the Midwestern aphorisms, and love of Cherry Coke, Warren Buffett was a ruthless capitalist — maybe the most famous one of our age. <br/><br/>Today on the show, we look at three of Buffett’s most influential deals and what they can teach us about the way modern capitalism works. <br/><br/><em>Read: </em><br>Our book: <a href="https://lnk.to/i3AukBdD"target="_blank"   >Planet Money: A Guide to the Economic Forces That Shape Your Life</a> <br>Our weekly longform <a href="https://n.pr/3zrFvUB"target="_blank"   >Planet Money newsletter</a><br>Our weekly <a href="https://www.npr.org/newsletter/indicator"target="_blank"   >Indicator round-up newsletter</a><br/><br/><em>Follow: </em><br><a href="https://n.pr/3FqLuws"target="_blank"   >Instagram</a><br><a href="https://n.pr/3sGZdrq"target="_blank"   >TikTok</a><br><a href="https://lnk.to/iCVDaW3C"target="_blank"   >YouTube</a><br><a href="https://n.pr/3h92GwS"target="_blank"   >Facebook</a><br/><br/><em>Support public media with NPR+ and enjoy perks for over 25 podcasts like this one. This show’s perks include bonus episodes and sponsor-free listening. Learn more at</em><a href="http://plus.npr.org/"target="_blank"   ><em> </em><em>plus.npr.org</em></a><em>.</em><br/><br/><em>This episode of </em>Planet Money<em> was produced by Emma Peaslee. It was edited by Marianne McCune. It was fact checked by Sierra Juarez with help from Vito Emanuel. Alex Goldmark is </em>Planet Money’<em>s executive producer. </em><br/><br/><br><em>Music: NPR Source Audio  - "Bang Bang Bumper Car," "Groovin On Through," and "Razor Blade Disco"</em><br/><br/>See <a href="https://pcm.adswizz.com">pcm.adswizz.com</a> for information about our collection and use of personal data for sponsorship and to manage your podcast sponsorship preferences.<br/><br/><a href="https://www.npr.org/about-npr/179878450/privacy-policy">NPR Privacy Policy</a>]]></content:encoded>
      <enclosure length="19499116" type="audio/mpeg" url="https://tracking.swap.fm/track/XvDEoI11TR00olTUO8US/prfx.byspotify.com/e/play.podtrac.com/npr-510289/npr.simplecastaudio.com/43b5acee-463e-4612-95ad-d2596d9dd337/episodes/8d760491-6c16-48ff-9f59-e4a0f4359191/audio/128/default.mp3?awCollectionId=43b5acee-463e-4612-95ad-d2596d9dd337&amp;awEpisodeId=8d760491-6c16-48ff-9f59-e4a0f4359191&amp;feed=hvWWWzRv&amp;t=podcast&amp;e=nx-s1-6065758&amp;p=510289&amp;d=1218&amp;size=19499116"/>
    </item>
<item>
      <title>Remembering Warren Buffett’s big bet</title>
      <description><![CDATA[Warren Buffett has died. And at <em>Planet Money</em>, we’re remembering a bet he once made. <br/><br/>Buffett is known for many things: his huge investment returns, his pledge to give away most of his wealth, his folksy charm, wisdom, and frugality. And then there’s that bet. <br/><br/>In 2006, Buffett bet a million dollars that over ten years, his investment in the most brainless, boring fund would do better than the investment of some of the smartest hedge fund managers in the world.<br/><br/>We talked about it in a show that <a href="https://www.npr.org/sections/money/2016/03/04/469247400/episode-688-brilliant-vs-boring"target="_blank"   >first aired in 2016</a>, hosted by Jacob Goldstein and David Kestenbaum. We’ll tell you how that bet turned out at the end of the show.<br/><br/><em>Read: </em><br>• Our book: <a href="https://lnk.to/i3AukBdD"target="_blank"   >Planet Money: A Guide to the Economic Forces That Shape Your Life</a> <br>• Our weekly longform <a href="https://n.pr/3zrFvUB"target="_blank"   >Planet Money newsletter</a><br>• Our weekly <a href="https://www.npr.org/newsletter/indicator"target="_blank"   >Indicator round-up newsletter</a><br/><br/><em>Follow: </em><br>• <a href="https://n.pr/3FqLuws"target="_blank"   >Instagram</a><br>• <a href="https://n.pr/3sGZdrq"target="_blank"   >TikTok</a><br>• <a href="https://lnk.to/iCVDaW3C"target="_blank"   >YouTube</a><br>• <a href="https://n.pr/3h92GwS"target="_blank"   >Facebook</a><br/><br/><em>Support public media with NPR+ and enjoy perks for over 25 podcasts like this one. This show’s perks include bonus episodes and sponsor-free listening. Learn more at</em><a href="http://plus.npr.org/"target="_blank"   ><em> plus.npr.org</em></a><em>.</em><br/><br/><em>This episode of</em> Planet Money<em> was hosted by Jacob Goldstein and David Kestenbaum. It was produced by Nick Fountain. Alex Goldmark is </em>Planet Money<em>'s executive producer. </em><br/><br/>See <a href="https://pcm.adswizz.com">pcm.adswizz.com</a> for information about our collection and use of personal data for sponsorship and to manage your podcast sponsorship preferences.<br/><br/><a href="https://www.npr.org/about-npr/179878450/privacy-policy">NPR Privacy Policy</a>]]></description>
      <pubDate>Wed, 02 Dec 2026 08:00:00 +0000</pubDate>
      <guid isPermaLink="false">e7faeb51-4a8e-4fa7-a421-fb1ddd0a0722</guid>
      <link>https://www.npr.org/2026/12/02/nx-s1-6060870/warren-buffett-obituary-seides-bet-index-hedge</link>
      <itunes:block>no</itunes:block>
      <itunes:title>Remembering Warren Buffett’s big bet</itunes:title>
      <itunes:image href="https://npr.brightspotcdn.com/dims3/default/strip/false/crop/3000x3000+0+0/resize/3000/quality/66/format/jpg/?url=https%3A%2F%2Fnpr-production-npr.s3.us-east-1.amazonaws.com%2Fbrightspot%2F19%2Fd2%2F6c5c11d34e44889e29fc45f1422d%2Fd1b5d557-135b-449e-a722-cef22a5c943b.jpg"/>
      <media:thumbnail height="720" width="1280" url="https://npr.brightspotcdn.com/dims3/default/strip/false/crop/3377x1900+0+0/resize/1280/quality/66/format/jpg/?url=https%3A%2F%2Fnpr-production-npr.s3.us-east-1.amazonaws.com%2Fbrightspot%2F62%2F8b%2Ff6b441d64af2bb5c66806e87d775%2F447cb079-6024-4aed-8f39-e64bff8d0ff4.jpg"/>
      <itunes:duration>1268</itunes:duration>
      <itunes:explicit>no</itunes:explicit>
      <itunes:episodeType>full</itunes:episodeType>
      <content:encoded><![CDATA[Warren Buffett has died. And at <em>Planet Money</em>, we’re remembering a bet he once made. <br/><br/>Buffett is known for many things: his huge investment returns, his pledge to give away most of his wealth, his folksy charm, wisdom, and frugality. And then there’s that bet. <br/><br/>In 2006, Buffett bet a million dollars that over ten years, his investment in the most brainless, boring fund would do better than the investment of some of the smartest hedge fund managers in the world.<br/><br/>We talked about it in a show that <a href="https://www.npr.org/sections/money/2016/03/04/469247400/episode-688-brilliant-vs-boring"target="_blank"   >first aired in 2016</a>, hosted by Jacob Goldstein and David Kestenbaum. We’ll tell you how that bet turned out at the end of the show.<br/><br/><em>Read: </em><br>• Our book: <a href="https://lnk.to/i3AukBdD"target="_blank"   >Planet Money: A Guide to the Economic Forces That Shape Your Life</a> <br>• Our weekly longform <a href="https://n.pr/3zrFvUB"target="_blank"   >Planet Money newsletter</a><br>• Our weekly <a href="https://www.npr.org/newsletter/indicator"target="_blank"   >Indicator round-up newsletter</a><br/><br/><em>Follow: </em><br>• <a href="https://n.pr/3FqLuws"target="_blank"   >Instagram</a><br>• <a href="https://n.pr/3sGZdrq"target="_blank"   >TikTok</a><br>• <a href="https://lnk.to/iCVDaW3C"target="_blank"   >YouTube</a><br>• <a href="https://n.pr/3h92GwS"target="_blank"   >Facebook</a><br/><br/><em>Support public media with NPR+ and enjoy perks for over 25 podcasts like this one. This show’s perks include bonus episodes and sponsor-free listening. Learn more at</em><a href="http://plus.npr.org/"target="_blank"   ><em> plus.npr.org</em></a><em>.</em><br/><br/><em>This episode of</em> Planet Money<em> was hosted by Jacob Goldstein and David Kestenbaum. It was produced by Nick Fountain. Alex Goldmark is </em>Planet Money<em>'s executive producer. </em><br/><br/>See <a href="https://pcm.adswizz.com">pcm.adswizz.com</a> for information about our collection and use of personal data for sponsorship and to manage your podcast sponsorship preferences.<br/><br/><a href="https://www.npr.org/about-npr/179878450/privacy-policy">NPR Privacy Policy</a>]]></content:encoded>
      <enclosure length="20289079" type="audio/mpeg" url="https://tracking.swap.fm/track/XvDEoI11TR00olTUO8US/prfx.byspotify.com/e/play.podtrac.com/npr-510289/npr.simplecastaudio.com/43b5acee-463e-4612-95ad-d2596d9dd337/episodes/4b9b0914-6963-4cc2-82aa-387784a10e4c/audio/128/default.mp3?awCollectionId=43b5acee-463e-4612-95ad-d2596d9dd337&amp;awEpisodeId=4b9b0914-6963-4cc2-82aa-387784a10e4c&amp;feed=hvWWWzRv&amp;t=podcast&amp;e=nx-s1-6060870&amp;p=510289&amp;d=1268&amp;size=20289079"/>
    </item>
<item>
      <title>The economics of podcasting and NPR+</title>
      <description><![CDATA[NPR launched NPR+ to give podcast listeners (a.k.a. you) a way to support public media. But how does the NPR+ business model actually work?<br/><br/>On today’s show, we look under the hood of our subscriptions business: unpacking where the money goes, what it means to us at <em>Planet Money</em>, and how our little corner of the podcast economy works. We’ll also explain why NPR is winding down <em>Planet Money+</em> and other single-show subscriptions.<br/><br/><em>This was originally released as a Planet Money bonus episode. We’re sharing it now with everyone in the feed.</em><br/><br/>You can learn more about NPR+ <a href="https://plus.npr.org/"target="_blank"   >here</a>.<br/><br/><em>Read: </em><br>- Our book: <a href="https://lnk.to/i3AukBdD"target="_blank"   >Planet Money: A Guide to the Economic Forces That Shape Your Life</a><br>- Our weekly longform <a href="https://n.pr/3zrFvUB"target="_blank"   >Planet Money newsletter</a><br>- Our weekly <a href="https://www.npr.org/newsletter/indicator"target="_blank"   >Indicator round-up newsletter</a><br/><br/><em>Follow: </em><br>- <a href="https://n.pr/3FqLuws"target="_blank"   >Instagram</a><br>- <a href="https://n.pr/3sGZdrq"target="_blank"   >TikTok</a><br>- <a href="https://lnk.to/iCVDaW3C"target="_blank"   >YouTube</a><br>- <a href="https://n.pr/3h92GwS"target="_blank"   >Facebook</a><br/><br/><em>Support public media with NPR+ and enjoy perks for over 25 podcasts like this one. This show’s perks include bonus episodes and sponsor-free listening. Learn more at </em><a href="http://plus.npr.org/"target="_blank"   ><em>plus.npr.org</em></a><em>.</em><br/><br/><em>This episode was produced by Brent Baughman with help from Viet Le. Alex Goldmark is Planet Money’s executive producer. He also edited this episode.</em><br/><br/>See <a href="https://pcm.adswizz.com">pcm.adswizz.com</a> for information about our collection and use of personal data for sponsorship and to manage your podcast sponsorship preferences.<br/><br/><a href="https://www.npr.org/about-npr/179878450/privacy-policy">NPR Privacy Policy</a>]]></description>
      <pubDate>Fri, 27 Nov 2026 22:00:00 +0000</pubDate>
      <guid isPermaLink="false">c1a4114a-d661-4e44-8e4b-6f0c0833878c</guid>
      <link>https://www.npr.org/2026/11/27/nx-s1-6053171/the-economics-of-podcasting-and-npr</link>
      <itunes:block>no</itunes:block>
      <itunes:title>The economics of podcasting and NPR+</itunes:title>
      <itunes:image href="https://npr.brightspotcdn.com/dims3/default/strip/false/crop/3000x3000+0+0/resize/3000/quality/66/format/jpg/?url=https%3A%2F%2Fnpr-production-npr.s3.us-east-1.amazonaws.com%2Fbrightspot%2Fda%2Fc7%2F076e87af4772a32660ed45e2c82a%2F71b61063-6efa-4d0a-a7b4-a4e80a956c73.jpg"/>
      <media:thumbnail height="720" width="1280" url="https://npr.brightspotcdn.com/dims3/default/strip/false/crop/3377x1900+0+0/resize/1280/quality/66/format/jpg/?url=https%3A%2F%2Fnpr-production-npr.s3.us-east-1.amazonaws.com%2Fbrightspot%2F6e%2F8c%2Fabee6ebb4bd2990a9412a76c9618%2Fa2416fee-b070-413f-a77b-65d93d3704f2.png"/>
      <itunes:duration>1451</itunes:duration>
      <itunes:explicit>no</itunes:explicit>
      <itunes:episodeType>full</itunes:episodeType>
      <content:encoded><![CDATA[NPR launched NPR+ to give podcast listeners (a.k.a. you) a way to support public media. But how does the NPR+ business model actually work?<br/><br/>On today’s show, we look under the hood of our subscriptions business: unpacking where the money goes, what it means to us at <em>Planet Money</em>, and how our little corner of the podcast economy works. We’ll also explain why NPR is winding down <em>Planet Money+</em> and other single-show subscriptions.<br/><br/><em>This was originally released as a Planet Money bonus episode. We’re sharing it now with everyone in the feed.</em><br/><br/>You can learn more about NPR+ <a href="https://plus.npr.org/"target="_blank"   >here</a>.<br/><br/><em>Read: </em><br>- Our book: <a href="https://lnk.to/i3AukBdD"target="_blank"   >Planet Money: A Guide to the Economic Forces That Shape Your Life</a><br>- Our weekly longform <a href="https://n.pr/3zrFvUB"target="_blank"   >Planet Money newsletter</a><br>- Our weekly <a href="https://www.npr.org/newsletter/indicator"target="_blank"   >Indicator round-up newsletter</a><br/><br/><em>Follow: </em><br>- <a href="https://n.pr/3FqLuws"target="_blank"   >Instagram</a><br>- <a href="https://n.pr/3sGZdrq"target="_blank"   >TikTok</a><br>- <a href="https://lnk.to/iCVDaW3C"target="_blank"   >YouTube</a><br>- <a href="https://n.pr/3h92GwS"target="_blank"   >Facebook</a><br/><br/><em>Support public media with NPR+ and enjoy perks for over 25 podcasts like this one. This show’s perks include bonus episodes and sponsor-free listening. Learn more at </em><a href="http://plus.npr.org/"target="_blank"   ><em>plus.npr.org</em></a><em>.</em><br/><br/><em>This episode was produced by Brent Baughman with help from Viet Le. Alex Goldmark is Planet Money’s executive producer. He also edited this episode.</em><br/><br/>See <a href="https://pcm.adswizz.com">pcm.adswizz.com</a> for information about our collection and use of personal data for sponsorship and to manage your podcast sponsorship preferences.<br/><br/><a href="https://www.npr.org/about-npr/179878450/privacy-policy">NPR Privacy Policy</a>]]></content:encoded>
      <enclosure length="23220602" type="audio/mpeg" url="https://tracking.swap.fm/track/XvDEoI11TR00olTUO8US/prfx.byspotify.com/e/play.podtrac.com/npr-510289/npr.simplecastaudio.com/43b5acee-463e-4612-95ad-d2596d9dd337/episodes/0e664c82-59be-42a0-a5df-6a001ae5216e/audio/128/default.mp3?awCollectionId=43b5acee-463e-4612-95ad-d2596d9dd337&amp;awEpisodeId=0e664c82-59be-42a0-a5df-6a001ae5216e&amp;feed=hvWWWzRv&amp;t=podcast&amp;e=nx-s1-6053171&amp;p=510289&amp;d=1451&amp;size=23220602"/>
    </item>
</channel>
</rss>
"""#

    static let podnews = #"""
<?xml version="1.0" encoding="UTF-8"?><?xml-stylesheet type="text/css" href="https://podnews.net/_static/xml-style.css"?><rss version="2.0" xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd" xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:atom="http://www.w3.org/2005/Atom" xmlns:content="http://purl.org/rss/1.0/modules/content/"  xmlns:media="http://search.yahoo.com/mrss/" xmlns:podcast="https://podcastindex.org/namespace/1.0">
<channel><link>https://podnews.net</link><atom:link rel="self" href="https://podnews.net/rss" />
<atom:link rel="hub" href="https://amazinglybrilliant.superfeedr.com/" />
<atom:link rel="payment" href="https://podnews.net/article/advertising" /><title>Podnews Daily - podcast industry and podcasting news</title><description>Daily news for people in podcasting - from Apple Podcasts to Spotify and YouTube; Amy Poehler to Crime Junkie and Joe Rogan, indie podcasting to the biggest hits. Whether it's the newest show from Goalhanger, the latest signing from The Ringer, advertising information from Magellan AI or Podtrac, research including the most popular podcasts to listen to, or updates from The Daily from The New York Times, we cover it all, every weekday.

Podnews also covers the latest podcast jobs and events - and we help you with new podcasts to listen to. Our podcast is updated weekdays at 7a Eastern; but you can also visit https://podnews.net to get our free newsletter, for all the stories whenever you need them.

Email: editor@podnews.net</description><language>en-gb</language><generator>Podnews LLC</generator><copyright>2026 Podnews LLC</copyright><itunes:explicit>false</itunes:explicit><itunes:new-feed-url>https://podnews.net/rss</itunes:new-feed-url><lastBuildDate>Sun, 06 Dec 2026 11:00:13 +0000</lastBuildDate><podcast:location geo="geo:-27.4679,153.028" osm="R11677792" country="au" rel="creator">Brisbane, Australia</podcast:location><podcast:follow url="https://podnews.net/podcast/i8xe9/follow.json" /><pubDate>Fri, 04 Dec 2026 11:57:03 +0000</pubDate>
<skipDays>
  <day>Saturday</day>
  <day>Sunday</day>
</skipDays>
<skipHours>
  <hour>0</hour>
  <hour>1</hour>
  <hour>2</hour>
  <hour>3</hour>
  <hour>4</hour>
  <hour>5</hour>
  <hour>6</hour>
  <hour>15</hour>
  <hour>16</hour>
  <hour>17</hour>
  <hour>18</hour>
  <hour>19</hour>
  <hour>20</hour>
  <hour>21</hour>
  <hour>22</hour>
  <hour>23</hour>
</skipHours><podcast:guid>9b024349-ccf0-5f69-a609-6b82873eab3c</podcast:guid>
<podcast:funding url="https://podnews.net/donate">Support us</podcast:funding>
<podcast:value type="lightning" method="keysend">
<podcast:valueRecipient name="Podnews" type="lnaddress" address="james@podnews.net" split="100" />
</podcast:value>
<podcast:podping usesPodping="true"/>
<podcast:person role="host" group="cast" img="https://james.cridland.net/james-cridland-thumbnail.jpg" href="https://james.cridland.net/">James Cridland</podcast:person>
<itunes:author>Podnews LLC</itunes:author>
<itunes:owner><itunes:name>Podnews LLC</itunes:name><itunes:email>editor+dailyrss@podnews.net</itunes:email></itunes:owner>
<itunes:subtitle>Daily news for the podcast and on-demand audio industry - from Apple Podcasts to Spotify, YouTube Music to Joe Rogan. Podnews also covers the latest jobs and events and trending shows in a short update every weekday. editor@podnews.net</itunes:subtitle>
<itunes:keywords>podcasting,radio,pod news</itunes:keywords>
<itunes:category text="News"><itunes:category text="Daily News"/></itunes:category>
<itunes:category text="Technology"></itunes:category>
<itunes:type>episodic</itunes:type>
<itunes:image href="https://podnews.net/static/podnews-2000x2000.png" />
<image><url>https://podnews.net/static/_favicons/apple-icon.png</url><title>Podnews Daily - podcast industry and podcasting news</title><link>https://podnews.net</link></image>
<podcast:updateFrequency rrule="FREQ=DAILY;INTERVAL=1;BYDAY=MO,TU,WE,TH,FR">Every weekday</podcast:updateFrequency>
<podcast:podroll>
 <podcast:remoteItem feedGuid="396d9ae0-da7e-5557-b894-b606231fa3ea" feedUrl="https://feeds.buzzsprout.com/1538779.rss" />
 <podcast:remoteItem feedGuid="d04f3195-25e8-52d9-b87f-969251009f1e" feedUrl="https://feeds.buzzsprout.com/2105583.rss" />
 <podcast:remoteItem feedGuid="dc87f50b-8c0d-5980-8f2d-067dde67c7e4" feedUrl="https://podnews.net/sitemap/trailers.xml" />
</podcast:podroll>
<podcast:locked>yes</podcast:locked>
<podcast:publisher><podcast:remoteItem feedGuid="d76ccec7-e6df-5616-9d7d-8dc1fb9d9820" medium="publisher"  feedUrl="https://podnews.net/static/feeds/publisher.xml" /></podcast:publisher><category>podcasting</category>
<category>radio</category>
<ttl>30</ttl><item>
<title>Acast+Libsyn is already #1 publisher, beating Spotify</title>
<link>https://podnews.net/update/acast-plus-libsyn-no1</link>
<pubDate>Fri, 04 Dec 2026 11:52:54 +0000</pubDate>
<podcast:transcript url="https://podnews.net/audio/podnews261204.mp3.vtt" type="text/vtt" rel="captions"/>
<description><![CDATA[The data is in Podscribe's monthly podcast ranker.

Sponsored by David Senra. David Senra: Conversations with the greatest living founders like Sam Altman, Michael Dell, Daniel Ek and Tobi Lütke. Listen now <a href="https://podnews.net/cc/3862">https://podnews.net/cc/3862</a>

Visit <a href="https://podnews.net/update/acast-plus-libsyn-no1">https://podnews.net/update/acast-plus-libsyn-no1</a> for the story links in full, and to get our daily newsletter.]]></description>
<content:encoded><![CDATA[<p><i>Sponsored by <strong>David Senra</strong>. David Senra: Conversations with the greatest living founders like Sam Altman, Michael Dell, Daniel Ek and Tobi Lütke. <a class="l" style="font-weight:bold;color:#BC1515" href="https://podnews.net/class-click/3862/2026-12-04">Listen now</a></i></p><ul>
<li>Podscribe released its November 2026 rankings, and it shows the potential of the <a href="https://podnews.net/update/acast-acquires-libsyn">Libsyn acquisition by Acast</a>, which was announced earlier in the week.</p>
<ul>
<li>Podscribe's <a href="https://podscribe.com/top-publishers/november-2026?utm_source=podnews.net&amp;utm_medium=rss&amp;utm_campaign=podnews.net%3A2026-12-04">publisher ranker</a> shows that, for downloads/views, a combined Acast + Libsyn Ads will comfortably overtake Spotify's shows to be the #1 podcast publisher, with 429.8 million for Acast+Libsyn, and 409.4 million for shows published by Spotify. The next largest is Audacy, with 207 million. The ranker also shows total reach.</li>
<li><a href="https://podscribe.com/podcast-rankings/november-2026?utm_source=podnews.net&amp;utm_medium=rss&amp;utm_campaign=podnews.net%3A2026-12-04">The podcast ranker</a> for audio reach has Crime Junkie (Red Seat Ventures) at #1, with The Daily (New York Times) at #2, and Joe Rogan (Spotify) at #3. Joe Rogan has increased his reach by 34%, the data says. For &quot;plays per month&quot;, which includes video, The MeidasTouch Podcast is at #1, with Steven Bartlett's Diary of a CEO at #2.</li>
<li><a href="https://podscribe.com/top-advertisers/november-2026?utm_source=podnews.net&amp;utm_medium=rss&amp;utm_campaign=podnews.net%3A2026-12-04">The advertiser ranker</a> once more places online retailer Quince at the top; with Mint Mobile at #2, and digital picture frame company Aura Frames at #3.</li>
</ul>
</li>
<li>The <a href="https://podnews.net/podcast/i5hv2"><cite>Podnews Weekly Review</cite></a> this week talks with Greg Glenday, the CEO of Acast, and Brendan Monaghan, the CEO of Libsyn, about <a href="https://podnews.net/update/acast-acquires-libsyn">Libsyn's acquisition by Acast</a>, which is the biggest podcasting deal of the year. <a href="https://weekly.podnews.net/1538779/episodes/20223122-acast-buys-libsyn-for-103-million-we-speak-to-the-ceos?utm_source=podnews.net&amp;utm_medium=rss&amp;utm_campaign=podnews.net%3A2026-12-04">You can watch or listen here</a>, or in your favourite podcast app.</p>
<ul>
<li>Brendan Monaghan tells us that he's staying on with Acast; Glenday suggests that Monaghan's experience will be invaluable to the enlarged company.</li>
<li>Monaghan admitted that Libsyn's tech work has been slow - &quot;technology takes a little longer when you've got a 20-year-old stack&quot; - but that the team are being very thoughtful with how the transition to Acast's technology will work, and how creators will be carefully communicated with.</li>
<li>Glenday suggests that the combined company will have more scale and &quot;surface area&quot; of supply to the increased demand that podcasting is seeing.</li>
<li>When asked what Acast's next acquisition would be, Glenday understandably wouldn't tell us. &quot;I've been up since three o'clock this morning&quot;, he said: &quot;Can't you give me 48 hours?&quot; Fair enough.</li>
</ul>
</li>
<li><a href="https://podnews.net/press-release/crossed-wires-27-first-acts">Crossed Wires, the largest podcast festival in the world, has announced its first shows</a> - including Adam Buxton, Page 94 the Private Eye Podcast, and Horrible Histories among others. The event is in Sheffield in the UK, from July 1-4. Tickets go on sale next Monday.</li>
</ul><p><a href="https://podnews.net/update/acast-plus-libsyn-no1"><B>&gt; &gt; &gt; Read more of today’s podcast industry news stories on the Podnews website</b></a>: and get our free daily newsletter.</p><P><B>Classifieds</B> - <a href="https://podnews.net/classifieds/">your job or ad here</a></P><ul><li><a href="https://podnews.net/class-click/3819/2026-12-04" rel="sponsored">Discover #MyChinaStory</a> &mdash; What really happens when you land in China? From unexpected careers to midnight street food, hear real stories from life in China in #MyChinaStory, a special Takeaway Chinese series.</li></ul></P><P><B>Gold supporters:</B> <a href="https://www.buzzsprout.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Buzzsprout</a>, <a href="https://mowpod.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Mowpod</a>, <a href="https://www.beehiiv.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Beehiiv</a>, <a href="https://100mba.net/escape/?utm_source=partners&utm_medium=leadgen&utm_content=Podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The $100 MBA</a>, <a href="https://www.podbean.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podbean</a>, <a href="https://podglomerate.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Podglomerate</a>, <a href="https://cloud10.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cloud10</a>, <a href="https://soundsprofitable.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sounds Profitable</a>, <a href="https://www.pavestudios.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PAVE Studios</a>, <a href="https://magid.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Magid</a>, <a href="https://podscribe.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podscribe</a>, <a href="https://podprotect.net/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PodProtect - podcast identity pr</a>, <a href="https://simplecast.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Simplecast</a>, <a href="https://redcircle.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">RedCircle</a>, <a href="https://libsyn.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Libsyn</a>, <a href="https://www.cohostpodcasting.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cohost</a>, <a href="https://www.scicommedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Scicomm Media</a>, <a href="https://audioboom.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">audioBoom</a>, <a href="https://www.contentcreatorsaccountant.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Content Creator's Accountant</a>, <a href="https://www.audiohook.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Audiohook</a>, <a href="https://www.jaraudio.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jar Podcast Solutions</a>, <a href="https://awesound.com/podcasting?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Awesound</a>, <a href="https://www.weeditpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">We Edit Podcasts</a>, <a href="https://www.podpage.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podpage websites</a>, <a href="https://www.acast.com/en?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Acast</a></P><P><B>Silver supporters:</B> <a href="https://audaciaaudio.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Audacia Audio</a>, <a href="https://www.gamutpodcasts.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Gamut Podcast Network</a>, <a href="https://wearebumper.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Bumper</a>, <a href="https://soundsdebatable.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sounds Debatable</a>, <a href="https://truenativemedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">True Native Media</a>, <a href="https://www.magellan.ai/?SQF_SOURCE=podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Magellan AI</a>, <a href="https://nomono.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Nomono</a>, <a href="https://www.podiumpodcastco.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podium </a>, <a href="https://podanalyst.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PodAnalyst</a>, <a href="https://hypecast.one/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Hypecast</a>, <a href="https://arn.com.au/iheartpodcast-network-2/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">ARN's iHeartPodcast Network Aust</a>, <a href="https://jonekiri.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jonekiri</a>, <a href="https://podcasthalloffame.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Hall of Fame</a>, <a href="https://www.redseatventures.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Red Seat Ventures</a>, <a href="https://www.blubrry.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Blubrry</a>, <a href="https://www.podiumnetwork.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podium</a>, <a href="https://frequencyads.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Frequency</a>, <a href="https://voxtopica.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Voxtopica</a>, <a href="https://thepodcasthaven.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Podcast Haven</a>, <a href="https://tinkmedia.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Tink Media</a>, <a href="https://truefans.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Truefans</a>, <a href="https://companionarts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Companion Arts</a>, <a href="https://www.ausha.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Ausha</a>, <a href="https://castbox.fm?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Castbox</a>, <a href="https://podcastmovement.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Movement</a>, <a href="https://lockedonpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Locked On Podcast Network</a>, <a href="https://compliancepodcastnetwork.net?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Compliance Podcast Network</a>, <a href="https://iono.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">iono.fm</a>, <a href="https://soundstack.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">SoundStack</a>, <a href="https://www.powpr.co.uk/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">POW PR</a>, <a href="https://healthpodcastlibrary.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Health Podcast Library</a>, <a href="https://www.headliner.app/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Headliner</a>, <a href="https://www.jamstreetmedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jam Street Media</a>, <a href="https://www.rhapsodyvoices.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Rhapsody Voices</a>, <a href="https://sonicim.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sonic Influencer Marketing</a>, <a href="https://geni.us/DiversionPodsonPodNews?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Diversion Podcasts</a>, <a href="https://www.doubleelvis.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Double Elvis Productions</a>, <a href="https://transistor.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Transistor</a>, <a href="https://www.lemonadamedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Lemonada Media</a>, <a href="https://rephonic.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Rephonic</a>, <a href="https://thecreatorx.io/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">CreatorX</a>, <a href="https://podcastpartnership.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Partnership</a>, <a href="https://www.content10x.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Content10x</a>, <a href="https://cleanfeed.net/podcasting?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cleanfeed</a>, <a href="https://lowerstreet.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Lower Street</a>, <a href="https://revolverpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Revolver Podcasts</a>, <a href="https://adopter.media/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Adopter Media</a>, <a href="https://schoolofpodcasting.newzenler.com/courses/school-of-podcasting?coupon=podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">School of Podcasting</a>, <a href="https://podigy.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podigy</a>, <a href="https://signalhillinsights.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Signal Hill Insights</a></P><P>Our supporters pay for Podnews, so everyone can read it. <a rel="payment" href="https://podnews.net/support">Join them today.</a></P><P><small>Image: <a href="https://unsplash.com/photos/giant-signage-ywZMKsXGicc">Kyle Johnston</a></small></P>]]></content:encoded><guid isPermaLink="true">https://podnews.net/update/acast-plus-libsyn-no1</guid><itunes:episodeType>full</itunes:episodeType>
<itunes:title>Acast+Libsyn is already #1 publisher, beating Spotify</itunes:title>
<itunes:episode>2485</itunes:episode>
<itunes:explicit>false</itunes:explicit><itunes:image href="https://podnews.net/audio/podnews261204.jpeg" />
<podcast:socialInteract protocol="atproto" uri="at://did:plc:pzznkrzajsaqev3ffamg3jnr/app.bsky.feed.post/3n3tqdl2xxk2d" />
<podcast:socialInteract protocol="activitypub" accountId="@podnews" uri="https://social.podnews.net/users/podnews/statuses/117727915045293556" />
<enclosure url="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261204.mp3" type="audio/mpeg" length="4452315" />
<itunes:duration>277</itunes:duration>
<podcast:alternateEnclosure type="audio/aac" length="1190981" bitrate="32000" title="Low bitrate AAC">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261204.m4a" />
</podcast:alternateEnclosure><podcast:alternateEnclosure type="audio/mpeg" length="4452315" bitrate="128000" default="true" title="MP3">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261204.mp3" />
</podcast:alternateEnclosure>
<podcast:alternateEnclosure type="audio/opus" length="432982" bitrate="12000" title="Low bitrate Opus">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261204.opus" />
</podcast:alternateEnclosure>
</item>
<item>
<title>Spotify Wrapped for Creators is here</title>
<link>https://podnews.net/update/spotify-wrapped-26</link>
<pubDate>Thu, 03 Dec 2026 12:17:27 +0000</pubDate>
<podcast:transcript url="https://podnews.net/audio/podnews261203.mp3.vtt" type="text/vtt" rel="captions"/>
<description><![CDATA[Checking your podcast stats with Spotify is more fun than ever.

Sponsored by David Senra. David Senra: Conversations with the greatest living founders like Sam Altman, Michael Dell, Daniel Ek and Tobi Lütke. Listen now <a href="https://podnews.net/cc/3862">https://podnews.net/cc/3862</a>

Visit <a href="https://podnews.net/update/spotify-wrapped-26">https://podnews.net/update/spotify-wrapped-26</a> for the story links in full, and to get our daily newsletter.]]></description>
<content:encoded><![CDATA[<p><i>Sponsored by <strong>David Senra</strong>. David Senra: Conversations with the greatest living founders like Sam Altman, Michael Dell, Daniel Ek and Tobi Lütke. <a class="l" style="font-weight:bold;color:#BC1515" href="https://podnews.net/class-click/3862/2026-12-03">Listen now</a></i></p><ul>
<li>Spotify released <a href="https://creators.spotify.com/wrapped-for-creators?utm_source=podnews.net&amp;utm_medium=rss&amp;utm_campaign=podnews.net%3A2026-12-03">Wrapped for Creators</a>, which goes through the consumption data for your podcast - when they listen, how often they come back, and even the most popular emoji in the comments. It's available now within Spotify for Creators.</p>
<ul>
<li>From our stats - the <a href="https://podnews.net/podcast/i5hv2"><cite>Podnews Weekly Review</cite></a> is in the top 25% of videos on Spotify; we're the #1 show for <a href="https://podnews.net/uploads/WrappedForCreators-TopFans-portrait.png">24</a> fans; and we &quot;received more comments than 95% of all shows&quot; on the platform. In 2026 we got a total of seven.</li>
</ul>
</li>
<li><a href="https://podnews.net/press-release/triton-digitial-video">Triton Digital has launched video podcast advertising</a>, which it says will mean new revenue for podcast creators, and new inventory for advertisers. Video inventory can now be served alongside audio ads; the tools have been tested on Omny Studio in Australia with ARN, NOVA and Mamamia.</li>
<li>Want to use commercial music in your podcasts? Great news -  <a href="https://www.musicbusinessworldwide.com/stim-and-ifpi-sweden-launch-worlds-first-collective-license-for-music-in-podcasts-with-universal-music-on-board/?utm_source=podnews.net&amp;utm_medium=rss&amp;utm_campaign=podnews.net%3A2026-12-03">podcasts finally have a collective music license, covering songs and recordings in podcasts.</a> It covers five million recordings including music from Universal Music and independent record labels. Why isn't this the lead story in Podnews today? Because a) you can only use up to 60 seconds of each track; b) the maximum amount of music in your show can be no higher than 25%; and c) it only covers listening in... Sweden. It's a start, though.</li>
</ul><p><a href="https://podnews.net/update/spotify-wrapped-26"><B>&gt; &gt; &gt; Read more of today’s podcast industry news stories on the Podnews website</b></a>: and get our free daily newsletter.</p><P><B>Classifieds</B> - <a href="https://podnews.net/classifieds/">your job or ad here</a></P><ul><li><a href="https://podnews.net/class-click/3756/2026-12-03" rel="sponsored">Prep for Next Year with Podcast Vet John Wordock</a> &mdash; How&#39;s your planning for 2027 coming along? Not sure what to do about video and YouTube? From networks to newcomers, John Wordock focuses on building multimedia success. Contact him today.</li><li><a href="https://podnews.net/class-click/3700/2026-12-03" rel="sponsored">Grow Your YouTube Views, Watch Time & Subscribers</a> &mdash; Audiencelift, a YouTube Podcasts testing partner, helps drive real views, watch time and channel growth. Build your YT channel. Learn More!</li></ul></P><P><B>Gold supporters:</B> <a href="https://www.buzzsprout.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Buzzsprout</a>, <a href="https://mowpod.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Mowpod</a>, <a href="https://www.beehiiv.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Beehiiv</a>, <a href="https://www.podbean.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podbean</a>, <a href="https://100mba.net/escape/?utm_source=partners&utm_medium=leadgen&utm_content=Podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The $100 MBA</a>, <a href="https://cloud10.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cloud10</a>, <a href="https://podglomerate.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Podglomerate</a>, <a href="https://soundsprofitable.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sounds Profitable</a>, <a href="https://www.pavestudios.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PAVE Studios</a>, <a href="https://redcircle.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">RedCircle</a>, <a href="https://podprotect.net/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PodProtect - podcast identity pr</a>, <a href="https://libsyn.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Libsyn</a>, <a href="https://www.audiohook.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Audiohook</a>, <a href="https://magid.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Magid</a>, <a href="https://audioboom.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">audioBoom</a>, <a href="https://www.cohostpodcasting.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cohost</a>, <a href="https://www.scicommedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Scicomm Media</a>, <a href="https://www.contentcreatorsaccountant.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Content Creator's Accountant</a>, <a href="https://simplecast.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Simplecast</a>, <a href="https://podscribe.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podscribe</a>, <a href="https://www.jaraudio.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jar Podcast Solutions</a>, <a href="https://awesound.com/podcasting?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Awesound</a>, <a href="https://www.podpage.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podpage websites</a>, <a href="https://www.acast.com/en?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Acast</a>, <a href="https://www.weeditpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">We Edit Podcasts</a></P><P><B>Silver supporters:</B> <a href="https://audaciaaudio.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Audacia Audio</a>, <a href="https://www.gamutpodcasts.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Gamut Podcast Network</a>, <a href="https://wearebumper.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Bumper</a>, <a href="https://soundsdebatable.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sounds Debatable</a>, <a href="https://truenativemedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">True Native Media</a>, <a href="https://nomono.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Nomono</a>, <a href="https://www.magellan.ai/?SQF_SOURCE=podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Magellan AI</a>, <a href="https://thepodcasthaven.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Podcast Haven</a>, <a href="https://www.powpr.co.uk/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">POW PR</a>, <a href="https://iono.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">iono.fm</a>, <a href="https://www.redseatventures.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Red Seat Ventures</a>, <a href="https://voxtopica.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Voxtopica</a>, <a href="https://podcasthalloffame.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Hall of Fame</a>, <a href="https://www.podiumpodcastco.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podium </a>, <a href="https://castbox.fm?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Castbox</a>, <a href="https://tinkmedia.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Tink Media</a>, <a href="https://frequencyads.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Frequency</a>, <a href="https://www.blubrry.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Blubrry</a>, <a href="https://arn.com.au/iheartpodcast-network-2/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">ARN's iHeartPodcast Network Aust</a>, <a href="https://hypecast.one/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Hypecast</a>, <a href="https://podcastmovement.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Movement</a>, <a href="https://companionarts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Companion Arts</a>, <a href="https://jonekiri.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jonekiri</a>, <a href="https://soundstack.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">SoundStack</a>, <a href="https://compliancepodcastnetwork.net?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Compliance Podcast Network</a>, <a href="https://www.podiumnetwork.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podium</a>, <a href="https://lockedonpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Locked On Podcast Network</a>, <a href="https://podanalyst.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PodAnalyst</a>, <a href="https://truefans.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Truefans</a>, <a href="https://www.ausha.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Ausha</a>, <a href="https://healthpodcastlibrary.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Health Podcast Library</a>, <a href="https://www.headliner.app/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Headliner</a>, <a href="https://thecreatorx.io/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">CreatorX</a>, <a href="https://geni.us/DiversionPodsonPodNews?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Diversion Podcasts</a>, <a href="https://www.lemonadamedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Lemonada Media</a>, <a href="https://www.rhapsodyvoices.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Rhapsody Voices</a>, <a href="https://www.jamstreetmedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jam Street Media</a>, <a href="https://sonicim.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sonic Influencer Marketing</a>, <a href="https://transistor.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Transistor</a>, <a href="https://rephonic.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Rephonic</a>, <a href="https://www.doubleelvis.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Double Elvis Productions</a>, <a href="https://podcastpartnership.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Partnership</a>, <a href="https://www.content10x.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Content10x</a>, <a href="https://cleanfeed.net/podcasting?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cleanfeed</a>, <a href="https://adopter.media/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Adopter Media</a>, <a href="https://revolverpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Revolver Podcasts</a>, <a href="https://schoolofpodcasting.newzenler.com/courses/school-of-podcasting?coupon=podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">School of Podcasting</a>, <a href="https://podigy.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podigy</a>, <a href="https://lowerstreet.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Lower Street</a>, <a href="https://signalhillinsights.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Signal Hill Insights</a></P><P>Our supporters pay for Podnews, so everyone can read it. <a rel="payment" href="https://podnews.net/support">Join them today.</a></P><P><small>Image: Spotify</small></P>]]></content:encoded><guid isPermaLink="true">https://podnews.net/update/spotify-wrapped-26</guid><itunes:episodeType>full</itunes:episodeType>
<itunes:title>Spotify Wrapped for Creators is here</itunes:title>
<itunes:episode>2484</itunes:episode>
<itunes:explicit>false</itunes:explicit><itunes:image href="https://podnews.net/audio/podnews261203.jpeg" />
<podcast:socialInteract protocol="atproto" uri="at://did:plc:pzznkrzajsaqev3ffamg3jnr/app.bsky.feed.post/3n3rb7kw2eo2l" />
<podcast:socialInteract protocol="activitypub" accountId="@podnews" uri="https://social.podnews.net/users/podnews/statuses/117722347103964541" />
<enclosure url="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261203.mp3" type="audio/mpeg" length="5737998" />
<itunes:duration>358</itunes:duration>
<podcast:alternateEnclosure type="audio/aac" length="1530723" bitrate="32000" title="Low bitrate AAC">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261203.m4a" />
</podcast:alternateEnclosure><podcast:alternateEnclosure type="audio/mpeg" length="5737998" bitrate="128000" default="true" title="MP3">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261203.mp3" />
</podcast:alternateEnclosure>
<podcast:alternateEnclosure type="audio/opus" length="558870" bitrate="12000" title="Low bitrate Opus">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261203.opus" />
</podcast:alternateEnclosure>
</item>
<item>
<title>Acast acquires Libsyn</title>
<link>https://podnews.net/update/acast-acquires-libsyn</link>
<pubDate>Wed, 02 Dec 2026 10:56:49 +0000</pubDate>
<podcast:transcript url="https://podnews.net/audio/podnews261202.mp3.vtt" type="text/vtt" rel="captions"/>
<description><![CDATA[Acast becomes the largest pure-play podcast company in the US.

Sponsored by David Senra. David Senra: Conversations with the greatest living founders like Sam Altman, Michael Dell, Daniel Ek and Tobi Lütke. Listen now <a href="https://podnews.net/cc/3862">https://podnews.net/cc/3862</a>

Visit <a href="https://podnews.net/update/acast-acquires-libsyn">https://podnews.net/update/acast-acquires-libsyn</a> for the story links in full, and to get our daily newsletter.]]></description>
<content:encoded><![CDATA[<p><i>Sponsored by <strong>David Senra</strong>. David Senra: Conversations with the greatest living founders like Sam Altman, Michael Dell, Daniel Ek and Tobi Lütke. <a class="l" style="font-weight:bold;color:#BC1515" href="https://podnews.net/class-click/3862/2026-12-02">Listen now</a></i></p><ul>
<li>Podcast advertising and hosting company <a href="https://podnews.net/press-release/acast-libsyn">Libsyn has been acquired by Acast for $103 million</a>. “The US is the world’s largest podcast market, and this makes Acast the largest pure-play podcasting company here,” said Greg Glenday, CEO of Acast. “Creators get access to advertisers in more than 30 markets, advertisers get one partner for more than 200,000 podcasts across audio, video and beyond, and our shareholders get a stronger, more profitable Acast.”</p>
<ul>
<li>We have <strong>an exclusive interview</strong> with Acast CEO Greg Glenday, and Libsyn CEO Brendan Monaghan, in the <a href="https://podnews.net/podcast/i5hv2/listen"><cite>Podnews Weekly Review</cite></a> this Friday.</li>
</ul>
</li>
<li>The Libsyn brand will eventually disappear as part of the deal. Today, <a href="https://podnews.net/article/libsyn-history">we look back at the history of Libsyn</a> - and discover a company led by artists, who just wanted to &quot;liberate everyone&quot; from the cost of self-publishing. From co-founders with bright orange dyed hair, and a stock market symbol of <code>FU</code>, perhaps Libsyn’s purchase marks the end of the beginning of podcasting, and the last glimpse of this phase of podcasting's culture.</li>
<li>Matt MacDonald, who used to work with Acast but is now working for a local government analysis firm, <a href="https://www.linkedin.com/pulse/acast-libsyn-buying-audience-ad-load-matt-macdonald-d7yjc/?utm_source=podnews.net&amp;utm_medium=rss&amp;utm_campaign=podnews.net%3A2026-12-02">analysed the deal from a financial point of view</a>. He suggests the price is &quot;a premium for a flat-profit business with a shrinking subscription line&quot; - and that Acast &quot;needs Libsyn's creators, its advertiser book and a handful of top sellers. Almost everything else can go.&quot;</p>
<ul>
<li>Our Editor's opinion: for what it's worth: I'm not sure Matt's right. Acast's US company is growing much faster than the rest of the company, at <a href="https://podnews.net/update/dial-flipper-app#story2">+54%</a> year-on-year - yet its total plays only grew by +4% year-on-year. Acast needs more US inventory to sell; and Libsyn has signed a number of large US shows for advertising (which do not need to host on Libsyn to be represented by the company). Those deals are part of the value. Three years ago, I asked a senior Libsyn employee why the company was still in the hosting business at all. I was told it was much more profitable than ad-sales; but the company was complacent, and as a result Libsyn's hosting business is in trouble - underinvested and undervalued, it has lost about half of its market share of new episodes in the past four years, and for most Libsyn customers, a move to Acast's infrastructure would be an upgrade. It's probably good news for everyone.</li>
</ul>
</li>
</ul><p><a href="https://podnews.net/update/acast-acquires-libsyn"><B>&gt; &gt; &gt; Read more of today’s podcast industry news stories on the Podnews website</b></a>: and get our free daily newsletter.</p><P><B>Classifieds</B> - <a href="https://podnews.net/classifieds/">your job or ad here</a></P><ul><li><a href="https://podnews.net/class-click/3757/2026-12-02" rel="sponsored">SureTake: The AI-free podcast recorder</a> &mdash; The big platforms keep piling on AI features and charging you for them. SureTake records in studio quality and hands off cleanly to whatever you edit in. That’s it.</li><li><a href="https://podnews.net/class-click/3852/2026-12-02" rel="sponsored">🚙 Engage Listeners Before The Holidays</a> &mdash; It&#39;s your last chance to reach new listeners on their daily commute before the holidays - Book your Player FM campaign now!</li></ul></P><P><B>Gold supporters:</B> <a href="https://www.buzzsprout.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Buzzsprout</a>, <a href="https://mowpod.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Mowpod</a>, <a href="https://www.beehiiv.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Beehiiv</a>, <a href="https://www.podbean.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podbean</a>, <a href="https://100mba.net/escape/?utm_source=partners&utm_medium=leadgen&utm_content=Podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The $100 MBA</a>, <a href="https://podglomerate.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Podglomerate</a>, <a href="https://cloud10.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cloud10</a>, <a href="https://www.cohostpodcasting.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cohost</a>, <a href="https://redcircle.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">RedCircle</a>, <a href="https://simplecast.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Simplecast</a>, <a href="https://www.contentcreatorsaccountant.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Content Creator's Accountant</a>, <a href="https://podprotect.net/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PodProtect - podcast identity pr</a>, <a href="https://audioboom.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">audioBoom</a>, <a href="https://www.pavestudios.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PAVE Studios</a>, <a href="https://magid.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Magid</a>, <a href="https://libsyn.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Libsyn</a>, <a href="https://www.audiohook.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Audiohook</a>, <a href="https://podscribe.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podscribe</a>, <a href="https://www.scicommedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Scicomm Media</a>, <a href="https://soundsprofitable.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sounds Profitable</a>, <a href="https://www.jaraudio.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jar Podcast Solutions</a>, <a href="https://awesound.com/podcasting?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Awesound</a>, <a href="https://www.weeditpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">We Edit Podcasts</a>, <a href="https://www.podpage.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podpage websites</a>, <a href="https://www.acast.com/en?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Acast</a></P><P><B>Silver supporters:</B> <a href="https://audaciaaudio.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Audacia Audio</a>, <a href="https://www.gamutpodcasts.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Gamut Podcast Network</a>, <a href="https://wearebumper.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Bumper</a>, <a href="https://soundsdebatable.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sounds Debatable</a>, <a href="https://truenativemedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">True Native Media</a>, <a href="https://www.magellan.ai/?SQF_SOURCE=podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Magellan AI</a>, <a href="https://nomono.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Nomono</a>, <a href="https://tinkmedia.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Tink Media</a>, <a href="https://soundstack.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">SoundStack</a>, <a href="https://www.blubrry.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Blubrry</a>, <a href="https://thepodcasthaven.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">The Podcast Haven</a>, <a href="https://truefans.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Truefans</a>, <a href="https://frequencyads.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Frequency</a>, <a href="https://arn.com.au/iheartpodcast-network-2/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">ARN's iHeartPodcast Network Aust</a>, <a href="https://podanalyst.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">PodAnalyst</a>, <a href="https://www.podiumnetwork.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podium</a>, <a href="https://companionarts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Companion Arts</a>, <a href="https://www.powpr.co.uk/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">POW PR</a>, <a href="https://jonekiri.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jonekiri</a>, <a href="https://podcasthalloffame.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Hall of Fame</a>, <a href="https://podcastmovement.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Movement</a>, <a href="https://www.ausha.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Ausha</a>, <a href="https://www.podiumpodcastco.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podium </a>, <a href="https://iono.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">iono.fm</a>, <a href="https://compliancepodcastnetwork.net?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Compliance Podcast Network</a>, <a href="https://hypecast.one/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Hypecast</a>, <a href="https://castbox.fm?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Castbox</a>, <a href="https://voxtopica.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Voxtopica</a>, <a href="https://lockedonpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Locked On Podcast Network</a>, <a href="https://www.redseatventures.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Red Seat Ventures</a>, <a href="https://healthpodcastlibrary.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Health Podcast Library</a>, <a href="https://www.jamstreetmedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Jam Street Media</a>, <a href="https://rephonic.com?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Rephonic</a>, <a href="https://www.rhapsodyvoices.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Rhapsody Voices</a>, <a href="https://sonicim.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Sonic Influencer Marketing</a>, <a href="https://www.doubleelvis.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Double Elvis Productions</a>, <a href="https://www.headliner.app/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Headliner</a>, <a href="https://thecreatorx.io/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">CreatorX</a>, <a href="https://www.lemonadamedia.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Lemonada Media</a>, <a href="https://transistor.fm/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Transistor</a>, <a href="https://geni.us/DiversionPodsonPodNews?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Diversion Podcasts</a>, <a href="https://www.content10x.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Content10x</a>, <a href="https://podcastpartnership.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podcast Partnership</a>, <a href="https://cleanfeed.net/podcasting?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Cleanfeed</a>, <a href="https://revolverpodcasts.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Revolver Podcasts</a>, <a href="https://lowerstreet.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Lower Street</a>, <a href="https://adopter.media/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Adopter Media</a>, <a href="https://schoolofpodcasting.newzenler.com/courses/school-of-podcasting?coupon=podnews&utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">School of Podcasting</a>, <a href="https://podigy.co/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Podigy</a>, <a href="https://signalhillinsights.com/?utm_source=podnews.net&utm_medium=rss&utm_campaign=supporter">Signal Hill Insights</a></P><P>Our supporters pay for Podnews, so everyone can read it. <a rel="payment" href="https://podnews.net/support">Join them today.</a></P><P><small>Image: The Podcast Show London 2026</small></P>]]></content:encoded><guid isPermaLink="true">https://podnews.net/update/acast-acquires-libsyn</guid><itunes:episodeType>full</itunes:episodeType>
<itunes:title>Acast acquires Libsyn</itunes:title>
<itunes:episode>2483</itunes:episode>
<itunes:explicit>false</itunes:explicit><itunes:image href="https://podnews.net/audio/podnews261202.jpeg" />
<podcast:socialInteract protocol="atproto" uri="at://did:plc:pzznkrzajsaqev3ffamg3jnr/app.bsky.feed.post/3n3omdewjzg2y" />
<podcast:socialInteract protocol="activitypub" accountId="@podnews" uri="https://social.podnews.net/users/podnews/statuses/117716374143842084" />
<enclosure url="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261202.mp3" type="audio/mpeg" length="4755896" />
<itunes:duration>296</itunes:duration>
<podcast:alternateEnclosure type="audio/aac" length="1266443" bitrate="32000" title="Low bitrate AAC">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261202.m4a" />
</podcast:alternateEnclosure><podcast:alternateEnclosure type="audio/mpeg" length="4755896" bitrate="128000" default="true" title="MP3">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261202.mp3" />
</podcast:alternateEnclosure>
<podcast:alternateEnclosure type="audio/opus" length="462150" bitrate="12000" title="Low bitrate Opus">
  <podcast:source uri="https://op3.dev/e,pg=9b024349-ccf0-5f69-a609-6b82873eab3c/podnews.net/audio/podnews261202.opus" />
</podcast:alternateEnclosure>
</item>
</channel></rss>
"""#

    static let buzzsprout = #"""
<?xml version="1.0" encoding="UTF-8" ?>
<?xml-stylesheet href="https://rss.buzzsprout.com/styles.xsl" type="text/xsl"?>
<rss version="2.0" xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd" xmlns:podcast="https://podcastindex.org/namespace/1.0" xmlns:content="http://purl.org/rss/1.0/modules/content/" xmlns:psc="http://podlove.org/simple-chapters" xmlns:atom="http://www.w3.org/2005/Atom">
<channel>
  <atom:link href="https://rss.buzzsprout.com/1.rss" rel="self" type="application/rss+xml" />
  <atom:link href="https://pubsubhubbub.appspot.com/" rel="hub" xmlns="http://www.w3.org/2005/Atom" />
  <title>How to Start a Podcast</title>

  <lastBuildDate>Tue, 06 Oct 2026 14:50:47 -0400</lastBuildDate>
  <link>https://www.buzzsprout.com/1</link>
  <language>en-us</language>
  <copyright>© 2026 How to Start a Podcast</copyright>
  <podcast:locked>yes</podcast:locked>
  <podcast:location geo="geo:30.3321838,-81.65565099999999">Jacksonville, FL, USA</podcast:location>
    <podcast:guid>7d1a25c1-c5d2-540b-95eb-ba83ec2521de</podcast:guid>
  <itunes:author>Buzzsprout</itunes:author>
  <itunes:type>serial</itunes:type>
  <itunes:explicit>false</itunes:explicit>
  <description><![CDATA[<p>“How to Start a Podcast” is a serial podcast that teaches you how to create a podcast from scratch. Presented by Buzzsprout, this podcast is perfect for the newbie podcaster, the established podcaster who wants to make sure they have all their bases covered, or someone who wants to learn more about what it’s like to make a podcast. Start your podcast for FREE at Buzzsprout.com</p>]]></description>
  <generator>Buzzsprout (https://www.buzzsprout.com)</generator>
  <itunes:keywords>podcasting, how to podcast, podcast strategies, podcast tutorial</itunes:keywords>
  <itunes:owner>
    <itunes:name>Buzzsprout</itunes:name>
  </itunes:owner>
  <image>
     <url>https://storage.buzzsprout.com/tprx03v0tizrqo5txtadsc7on396?.jpg</url>
     <title>How to Start a Podcast</title>
     <link>https://www.buzzsprout.com/1</link>
  </image>
  <itunes:image href="https://storage.buzzsprout.com/tprx03v0tizrqo5txtadsc7on396?.jpg" />
  <itunes:category text="Education">
    <itunes:category text="How To" />
  </itunes:category>
  <itunes:category text="Education">
    <itunes:category text="Courses" />
  </itunes:category>
  <itunes:category text="Education" />
  <item>
    <itunes:title>The Key to Making Your Podcast Stand Out // Eric Nuzum</itunes:title>
    <title>The Key to Making Your Podcast Stand Out // Eric Nuzum</title>
    <itunes:summary><![CDATA[In this special bonus episode, Travis sits down with one of the godfathers of podcasting - Eric Nuzum.  Eric created and developed podcasts such as TED Radio Hour, Invisibilia, Fresh Air with Terry Gross, and many others and he shares that wisdom and expertise in his new book Make Noise: A Creator's Guide To Podcasting And Great Audio Storytelling. ]]></itunes:summary>
    <description><![CDATA[<p>In this special bonus episode, Travis sits down with one of the godfathers of podcasting - Eric Nuzum.<br/><br/>Eric created and developed podcasts such as <em>TED Radio Hour</em>, <em>Invisibilia</em>, <em>Fresh Air with Terry Gross</em>, and many others and he shares that wisdom and expertise in his new book <a href='https://www.amazon.com/Make-Noise-Creators-Podcasting-Storytelling/dp/1523504552/ref=sr_1_2?keywords=make+noise&amp;qid=1579813278&amp;sr=8-2'><b>Make Noise: A Creator&apos;s Guide To Podcasting And Great Audio Storytelling.</b></a></p>]]></description>
    <content:encoded><![CDATA[<p>In this special bonus episode, Travis sits down with one of the godfathers of podcasting - Eric Nuzum.<br/><br/>Eric created and developed podcasts such as <em>TED Radio Hour</em>, <em>Invisibilia</em>, <em>Fresh Air with Terry Gross</em>, and many others and he shares that wisdom and expertise in his new book <a href='https://www.amazon.com/Make-Noise-Creators-Podcasting-Storytelling/dp/1523504552/ref=sr_1_2?keywords=make+noise&amp;qid=1579813278&amp;sr=8-2'><b>Make Noise: A Creator&apos;s Guide To Podcasting And Great Audio Storytelling.</b></a></p>]]></content:encoded>
    <enclosure url="https://dts.podtrac.com/redirect.mp3/www.buzzsprout.com/1/episodes/2562823-the-key-to-making-your-podcast-stand-out-eric-nuzum.mp3" length="25757065" type="audio/mpeg" />
    <link>https://www.buzzsprout.com/1/2562823</link>
    <itunes:author>Eric Nuzum</itunes:author>
    <guid isPermaLink="false">Buzzsprout-2562823</guid>
    <pubDate>Fri, 02 Oct 2026 16:00:00 -0400</pubDate>
    <podcast:transcript url="https://www.buzzsprout.com/1/2562823/transcript" type="text/html" />
    <podcast:transcript url="https://www.buzzsprout.com/1/2562823/transcript.json" type="application/json" />
    <podcast:transcript url="https://www.buzzsprout.com/1/2562823/transcript.srt" type="application/x-subrip" />
    <podcast:transcript url="https://www.buzzsprout.com/1/2562823/transcript.vtt" type="text/vtt" />
    <itunes:duration>2144</itunes:duration>
    <itunes:keywords></itunes:keywords>
    <itunes:season>1</itunes:season>
    <itunes:episodeType>bonus</itunes:episodeType>
    <itunes:explicit>false</itunes:explicit>
  </item>
<item>
    <itunes:title>Podcast promotion: launching and growing your show</itunes:title>
    <title>Podcast promotion: launching and growing your show</title>
    <itunes:summary><![CDATA[In Episode 10 of How to Start a Podcast, you'll learn how to launch a new podcast and our top 5 marketing strategies to gain momentum early.  Next Steps: How to set up an Instagram account for your podcast (Video) Top 6 Ways to Promote a New Podcast (Video)Grow Your Podcast By Advertising in Podcast Apps (Blog)]]></itunes:summary>
    <description><![CDATA[<p>In Episode 10 of How to Start a Podcast, you&apos;ll learn how to launch a new podcast and our top 5 marketing strategies to gain momentum early.<br/><br/><b>Next Steps:</b></p><ul><li><a href='https://youtu.be/600qFHQzvC0'>How to set up an Instagram account for your podcast</a> (Video) </li><li><a href='https://youtu.be/qWqAnWQFfyA'>Top 6 Ways to Promote a New Podcast</a> (Video)</li><li><a href='https://www.buzzsprout.com/blog/advertising-in-podcast-apps'>Grow Your Podcast By Advertising in Podcast Apps</a> (Blog)</li></ul>]]></description>
    <content:encoded><![CDATA[<p>In Episode 10 of How to Start a Podcast, you&apos;ll learn how to launch a new podcast and our top 5 marketing strategies to gain momentum early.<br/><br/><b>Next Steps:</b></p><ul><li><a href='https://youtu.be/600qFHQzvC0'>How to set up an Instagram account for your podcast</a> (Video) </li><li><a href='https://youtu.be/qWqAnWQFfyA'>Top 6 Ways to Promote a New Podcast</a> (Video)</li><li><a href='https://www.buzzsprout.com/blog/advertising-in-podcast-apps'>Grow Your Podcast By Advertising in Podcast Apps</a> (Blog)</li></ul>]]></content:encoded>
    <enclosure url="https://dts.podtrac.com/redirect.mp3/www.buzzsprout.com/1/episodes/10167133-podcast-promotion-launching-and-growing-your-show.mp3" length="18505549" type="audio/mpeg" />
    <itunes:author>Buzzsprout</itunes:author>
    <guid isPermaLink="false">Buzzsprout-10167133</guid>
    <pubDate>Wed, 10 Jan 2024 00:00:00 -0500</pubDate>
    <podcast:transcript url="https://www.buzzsprout.com/1/10167133/transcript" type="text/html" />
    <podcast:transcript url="https://www.buzzsprout.com/1/10167133/transcript.json" type="application/json" />
    <podcast:transcript url="https://www.buzzsprout.com/1/10167133/transcript.srt" type="application/x-subrip" />
    <podcast:transcript url="https://www.buzzsprout.com/1/10167133/transcript.vtt" type="text/vtt" />
    <podcast:chapters url="https://www.buzzsprout.com/1/10167133/chapters.json" type="application/json" />
    <psc:chapters>
  <psc:chapter start="0:00" title="Don&#39;t trip at the finish line" />
  <psc:chapter start="1:36" title="The Grand Opening" />
  <psc:chapter start="3:07" title="The Soft Open" />
  <psc:chapter start="11:07" title="5x Marketing Strategies" />
  <psc:chapter start="23:26" title="Next steps" />
</psc:chapters>
    <itunes:duration>1540</itunes:duration>
    <itunes:keywords></itunes:keywords>
    <itunes:season>1</itunes:season>
    <itunes:episode>10</itunes:episode>
    <itunes:episodeType>full</itunes:episodeType>
    <itunes:explicit>false</itunes:explicit>
  </item>
<item>
    <itunes:title>Podcast directories: Apple, Spotify, and Google Podcasts</itunes:title>
    <title>Podcast directories: Apple, Spotify, and Google Podcasts</title>
    <itunes:summary><![CDATA[In Episode 09 of How to Start a Podcast, you'll learn how to submit your new podcast to all the top listening apps and directories.  Next Steps: Submit your Show to Apple Podcasts (Blog) Submit your Show to Spotify (Blog)Submit your show to Google Podcasts (Blog)Submit your show to the Podcast Index (Submission Form)]]></itunes:summary>
    <description><![CDATA[<p>In Episode 09 of How to Start a Podcast, you&apos;ll learn how to submit your new podcast to all the top listening apps and directories.<br/><br/><b>Next Steps:</b></p><ul><li><a href='https://www.buzzsprout.com/blog/submit-apple-podcasts'>Submit your Show to Apple Podcasts</a> (Blog) </li><li><a href='https://www.buzzsprout.com/blog/submit-podcast-spotify'>Submit your Show to Spotify</a> (Blog)</li><li><a href='https://www.buzzsprout.com/blog/submit-google-podcasts'>Submit your show to Google Podcasts</a> (Blog)</li><li><a href='https://podcastindex.org/add'>Submit your show to the Podcast Index</a> (Submission Form)</li></ul>]]></description>
    <content:encoded><![CDATA[<p>In Episode 09 of How to Start a Podcast, you&apos;ll learn how to submit your new podcast to all the top listening apps and directories.<br/><br/><b>Next Steps:</b></p><ul><li><a href='https://www.buzzsprout.com/blog/submit-apple-podcasts'>Submit your Show to Apple Podcasts</a> (Blog) </li><li><a href='https://www.buzzsprout.com/blog/submit-podcast-spotify'>Submit your Show to Spotify</a> (Blog)</li><li><a href='https://www.buzzsprout.com/blog/submit-google-podcasts'>Submit your show to Google Podcasts</a> (Blog)</li><li><a href='https://podcastindex.org/add'>Submit your show to the Podcast Index</a> (Submission Form)</li></ul>]]></content:encoded>
    <enclosure url="https://dts.podtrac.com/redirect.mp3/www.buzzsprout.com/1/episodes/10166258-podcast-directories-apple-spotify-and-google-podcasts.mp3" length="14763020" type="audio/mpeg" />
    <itunes:author>Buzzsprout</itunes:author>
    <guid isPermaLink="false">Buzzsprout-10166258</guid>
    <pubDate>Tue, 09 Jan 2024 00:00:00 -0500</pubDate>
    <podcast:transcript url="https://www.buzzsprout.com/1/10166258/transcript" type="text/html" />
    <podcast:transcript url="https://www.buzzsprout.com/1/10166258/transcript.json" type="application/json" />
    <podcast:transcript url="https://www.buzzsprout.com/1/10166258/transcript.srt" type="application/x-subrip" />
    <podcast:transcript url="https://www.buzzsprout.com/1/10166258/transcript.vtt" type="text/vtt" />
    <podcast:chapters url="https://www.buzzsprout.com/1/10166258/chapters.json" type="application/json" />
    <psc:chapters>
  <psc:chapter start="0:00" title="It&#39;s like a phone book..." />
  <psc:chapter start="0:30" title="What is a podcast directory?" />
  <psc:chapter start="4:48" title="Apple Podcasts" />
  <psc:chapter start="10:20" title="Spotify" />
  <psc:chapter start="12:34" title="Google Podcasts" />
  <psc:chapter start="13:44" title="Podcast Index" />
  <psc:chapter start="15:18" title="Other Directories" />
  <psc:chapter start="19:00" title="Next steps" />
</psc:chapters>
    <itunes:duration>1228</itunes:duration>
    <itunes:keywords></itunes:keywords>
    <itunes:season>1</itunes:season>
    <itunes:episode>9</itunes:episode>
    <itunes:episodeType>full</itunes:episodeType>
    <itunes:explicit>false</itunes:explicit>
  </item>
</channel>
</rss>
"""#

    static let libsyn = #"""
<?xml version="1.0" encoding="UTF-8"?>

<rss version="2.0"
  xmlns:atom="http://www.w3.org/2005/Atom"
  xmlns:cc="http://web.resource.org/cc/"
  xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd"
  xmlns:media="http://search.yahoo.com/mrss/"
  xmlns:content="http://purl.org/rss/1.0/modules/content/"
  xmlns:podcast="https://podcastindex.org/namespace/1.0"
  xmlns:googleplay="http://www.google.com/schemas/play-podcasts/1.0"
  xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#"
  xmlns:libsyn="https://rss.libsyn.com/ns.xml">

  <channel>
    <atom:link href="https://rss.libsyn.com/shows/60664/destinations/234448.xml" rel="self" type="application/rss+xml"/>
    <title>Ask a Spaceman!</title>
    <pubDate>Thu, 03 Dec 2026 12:04:19 +0000</pubDate>
    <lastBuildDate>Thu, 03 Dec 2026 12:04:19 +0000</lastBuildDate>
    <generator>Libsyn RSSgen 1.0</generator>
    <libsyn:show-id>60664</libsyn:show-id>
    
    <libsyn:last-updated>2026-12-01T00:07:42Z</libsyn:last-updated>
    
    <link>http://www.askaspaceman.com</link>
    <language>en</language>
    <copyright><![CDATA[Copyright 2015 Paul M. Sutter]]></copyright>
    <docs>http://www.askaspaceman.com</docs>
    <itunes:summary><![CDATA[You've got questions and astrophysicist Paul M. Sutter has answers - every episode you will come closer to complete knowledge of time and space!]]></itunes:summary>
    <image>
      <url>https://static.libsyn.com/p/assets/e/7/a/d/e7ad18c65ca60f1c88c4a68c3ddbc4f2/ask_a_spaceman_itunes.jpg</url>
      <title>Ask a Spaceman!</title>
      <link><![CDATA[http://www.askaspaceman.com]]></link>
    </image>
    <itunes:author>Paul M. Sutter</itunes:author>
		<itunes:category text="Science">
  <itunes:category text="Natural Sciences" />
</itunes:category>
<itunes:category text="Science">
  <itunes:category text="Astronomy" />
</itunes:category>
    <itunes:image href="https://static.libsyn.com/p/assets/e/7/a/d/e7ad18c65ca60f1c88c4a68c3ddbc4f2/ask_a_spaceman_itunes.jpg" />
    <itunes:explicit>false</itunes:explicit>
    <itunes:owner>
      <itunes:name>Paul M. Sutter</itunes:name>
      <itunes:email>askaspaceman@gmail.com</itunes:email>
    </itunes:owner>
    <description><![CDATA[You've got questions and astrophysicist Paul M. Sutter has answers - every episode you will come closer to complete knowledge of time and space!]]></description>
    
    <itunes:type>episodic</itunes:type>
    

    <itunes:keywords />

    

    
    <podcast:locked owner="askaspaceman@gmail.com">no</podcast:locked>
    
    
    
    
    
    <item>
      <title>Atacama Dark Sky Retreat: June 1-7 2027</title>
      <itunes:title>Atacama Dark Sky Retreat: June 1-7 2027</itunes:title>
      <pubDate>Thu, 03 Dec 2026 12:00:00 +0000</pubDate>
      <guid isPermaLink="false"><![CDATA[d23f30a4-c7bc-4bf9-9eff-a19b070c8069]]></guid>
      <link><![CDATA[https://askaspaceman.libsyn.com/atacama-dark-sky-retreat-june-1-7-2027]]></link>
      <description><![CDATA[<p class="MsoNormal">A special episode about the Atacama Dark Sky Retreat: June 1-7, 2027, at Nayara Alto Atacama in northern Chile, timed to the June 4 new moon. Twenty guests max. Details, booking, and deposits at <a href= "https://pmsutter.com/atacama">pmsutter.com/atacama.</a></p>]]></description>
      
      <content:encoded><![CDATA[<p class="MsoNormal">A special episode about the Atacama Dark Sky Retreat: June 1-7, 2027, at Nayara Alto Atacama in northern Chile, timed to the June 4 new moon. Twenty guests max. Details, booking, and deposits at <a href= "https://pmsutter.com/atacama">pmsutter.com/atacama.</a></p>]]></content:encoded>
      
      
      <enclosure url="https://dts.podtrac.com/redirect.mp3/pscrb.fm/rss/p/clrtpod.com/m/mgln.ai/e/35/traffic.libsyn.com/secure/askaspaceman/atacama_special.mp3?dest-id=234448" length="18586032" type="audio/mpeg" />
      <itunes:duration>13:28</itunes:duration>
      <itunes:explicit>false</itunes:explicit>
      
      
      <itunes:keywords />
      
      
      
      <itunes:image href="https://static.libsyn.com/p/assets/5/9/9/d/599d42a4164461cd5f2e77a3093c12a1/Screenshot_2026-11-06_at_7.40.19PM.png" />
      
      
      <itunes:episodeType>full</itunes:episodeType>
      
      <itunes:author>Paul M. Sutter</itunes:author>
      
      
      

      <libsyn:item-id>43673799</libsyn:item-id>
      
      <libsyn:last-updated>2026-12-03T12:04:01Z</libsyn:last-updated>
      
      
    </item>
<item>
      <title>AaS! 284: What's the Difference Between a GUT and a TOE?</title>
      <itunes:title>AaS! 284: What&#39;s the Difference Between a GUT and a TOE?</itunes:title>
      <pubDate>Tue, 17 Nov 2026 11:00:00 +0000</pubDate>
      <guid isPermaLink="false"><![CDATA[fcd9379c-39fe-492a-b167-0246a7d999fb]]></guid>
      <link><![CDATA[https://askaspaceman.libsyn.com/aas-284-whats-the-difference-between-a-gut-and-a-toe]]></link>
      <description><![CDATA[<p>What's the difference between a GUT and a TOE? Why is unifying the forces of nature so hard? And why do physicists keep trying anyway? I discuss these questions and more in today's Ask a Spaceman!</p> <p>Support the show: <a href= "http://www.patreon.com/pmsutter">http://www.patreon.com/pmsutter</a></p> <p>All episodes: <a href= "http://www.AskASpaceman.com">http://www.AskASpaceman.com</a></p> <p>Watch on YouTube: <a href= "http://www.youtube.com/PaulMSutter">http://www.youtube.com/PaulMSutter</a></p> <p>Read a book: <a href= "https://www.pmsutter.com/books">https://www.pmsutter.com/books</a></p> <p>Keep those questions about space, science, astronomy, astrophysics, physics, and cosmology coming to #AskASpaceman for COMPLETE KNOWLEDGE OF TIME AND SPACE!</p> <p>Big thanks to my top Patreon supporters this month: Justin G, Chris L, Alberto M, Corey D, Michael P, Naila, Sam R, Joshua, Scott M, Rob H, Scott M, Louis M, John W, Alexis, Gilbert M, Rob W, Jessica M, Jules R, Jim L, David S, Scott R, Heather, Mike S, Pete H, Steve S, Lisa R, Kevin B, Aileen G, Michael J, Phillip L, Steven B, Mark R, Alan B, Craig B, Richard K, Joe R, David P, Justin, Tracy F, Thomas K, James C, Syamkumar M, Mark D, Bruce A, Tim Z, Linda C, The Tired Jedi, Bob C, Stephen A, James R, Allen E, Michael S, Sheryl, David W, Chris, Michael S, Erlend A, James D, Karl W, Edward K, Scott K, Vivek D, M0PPET, Brad, Azra K, Steve R, M D Malahy, Brian O, Alonna M, Joseph B, Anders J, Blaine, Ry Guy, and Phil!</p> <p>Hosted by <a href="https://pmsutter.com">Paul M. Sutter</a>.</p>]]></description>
      
      <content:encoded><![CDATA[<p>What's the difference between a GUT and a TOE? Why is unifying the forces of nature so hard? And why do physicists keep trying anyway? I discuss these questions and more in today's Ask a Spaceman!</p> <p>Support the show: <a href= "http://www.patreon.com/pmsutter">http://www.patreon.com/pmsutter</a></p> <p>All episodes: <a href= "http://www.AskASpaceman.com">http://www.AskASpaceman.com</a></p> <p>Watch on YouTube: <a href= "http://www.youtube.com/PaulMSutter">http://www.youtube.com/PaulMSutter</a></p> <p>Read a book: <a href= "https://www.pmsutter.com/books">https://www.pmsutter.com/books</a></p> <p>Keep those questions about space, science, astronomy, astrophysics, physics, and cosmology coming to #AskASpaceman for COMPLETE KNOWLEDGE OF TIME AND SPACE!</p> <p>Big thanks to my top Patreon supporters this month: Justin G, Chris L, Alberto M, Corey D, Michael P, Naila, Sam R, Joshua, Scott M, Rob H, Scott M, Louis M, John W, Alexis, Gilbert M, Rob W, Jessica M, Jules R, Jim L, David S, Scott R, Heather, Mike S, Pete H, Steve S, Lisa R, Kevin B, Aileen G, Michael J, Phillip L, Steven B, Mark R, Alan B, Craig B, Richard K, Joe R, David P, Justin, Tracy F, Thomas K, James C, Syamkumar M, Mark D, Bruce A, Tim Z, Linda C, The Tired Jedi, Bob C, Stephen A, James R, Allen E, Michael S, Sheryl, David W, Chris, Michael S, Erlend A, James D, Karl W, Edward K, Scott K, Vivek D, M0PPET, Brad, Azra K, Steve R, M D Malahy, Brian O, Alonna M, Joseph B, Anders J, Blaine, Ry Guy, and Phil!</p> <p>Hosted by <a href="https://pmsutter.com">Paul M. Sutter</a>.</p>]]></content:encoded>
      
      
      <enclosure url="https://dts.podtrac.com/redirect.mp3/pscrb.fm/rss/p/clrtpod.com/m/mgln.ai/e/35/traffic.libsyn.com/secure/askaspaceman/AAS284_11152026_AdBR12m55sTO13m1s.mp3?dest-id=234448" length="56773499" type="audio/mpeg" />
      <itunes:duration>22:07</itunes:duration>
      <itunes:explicit>false</itunes:explicit>
      
      
      <itunes:keywords />
      
      
      <itunes:episode>284</itunes:episode>
      
      
      <itunes:image href="https://static.libsyn.com/p/assets/b/1/5/f/b15f3884bf4355e6a04421dee9605cbd/gut_toe_square.png" />
      
      
      <itunes:episodeType>full</itunes:episodeType>
      
      <itunes:author>Paul M. Sutter</itunes:author>
      
      
      

      <libsyn:item-id>43338764</libsyn:item-id>
      
      <libsyn:last-updated>2026-11-17T11:07:40Z</libsyn:last-updated>
      
      
      <libsyn:ad-markers>
        
        <libsyn:ad-marker type="pre" count="2" timestamp="0" />
        
        <libsyn:ad-marker type="mid" count="2" timestamp="779" />
        
        <libsyn:ad-marker type="post" count="4" timestamp="1327" />
        
      </libsyn:ad-markers>
      
    </item>
<item>
      <title>AaS! 283: What's Really Going on with UAPs?</title>
      <itunes:title>AaS! 283: What&#39;s Really Going on with UAPs?</itunes:title>
      <pubDate>Tue, 03 Nov 2026 11:00:00 +0000</pubDate>
      <guid isPermaLink="false"><![CDATA[21aabf68-e839-47e9-bdd5-68ff678db057]]></guid>
      <link><![CDATA[https://askaspaceman.libsyn.com/aas-283-whats-really-going-on-with-uaps]]></link>
      <description><![CDATA[<p>What are UFOs? What are the chances that aliens have visited the Earth? Why should we bother talking about it? I discuss these questions and more in today's Ask a Spaceman!</p> <p>Support the show: <a href= "http://www.patreon.com/pmsutter">http://www.patreon.com/pmsutter</a></p> <p>All episodes: <a href= "http://www.AskASpaceman.com">http://www.AskASpaceman.com</a></p> <p>Watch on YouTube: <a href= "http://www.youtube.com/PaulMSutter">http://www.youtube.com/PaulMSutter</a></p> <p>Read a book: <a href= "https://www.pmsutter.com/books">https://www.pmsutter.com/books</a></p> <p>Keep those questions about space, science, astronomy, astrophysics, physics, and cosmology coming to #AskASpaceman for COMPLETE KNOWLEDGE OF TIME AND SPACE!</p> <p>Big thanks to my top Patreon supporters this month: Justin G, Chris L, Alberto M, Corey D, Michael P, Naila, Sam R, Joshua, Scott M, Rob H, Scott M, Louis M, John W, Alexis, Gilbert M, Rob W, Jessica M, Jules R, Jim L, David S, Scott R, Heather, Mike S, Pete H, Steve S, Lisa R, Kevin B, Aileen G, Michael J, Phillip L, Steven B, Mark R, Alan B, Craig B, Richard K, Joe R, David P, Justin, Tracy F, Thomas K, James C, Syamkumar M, Mark D, Bruce A, Tim Z, Linda C, The Tired Jedi, Bob C, Stephen A, James R, Allen E, Michael S, Sheryl, David W, Chris, Michael S, Erlend A, James D, Karl W, Edward K, Scott K, Vivek D, M0PPET, Brad, Azra K, Steve R, M D Malahy, Brian O, Alonna M, Joseph B, Anders J, Blaine, Ry Guy, and Phil!</p> <p>Hosted by <a href="https://pmsutter.com">Paul M. Sutter</a>.</p>]]></description>
      
      <content:encoded><![CDATA[<p>What are UFOs? What are the chances that aliens have visited the Earth? Why should we bother talking about it? I discuss these questions and more in today's Ask a Spaceman!</p> <p>Support the show: <a href= "http://www.patreon.com/pmsutter">http://www.patreon.com/pmsutter</a></p> <p>All episodes: <a href= "http://www.AskASpaceman.com">http://www.AskASpaceman.com</a></p> <p>Watch on YouTube: <a href= "http://www.youtube.com/PaulMSutter">http://www.youtube.com/PaulMSutter</a></p> <p>Read a book: <a href= "https://www.pmsutter.com/books">https://www.pmsutter.com/books</a></p> <p>Keep those questions about space, science, astronomy, astrophysics, physics, and cosmology coming to #AskASpaceman for COMPLETE KNOWLEDGE OF TIME AND SPACE!</p> <p>Big thanks to my top Patreon supporters this month: Justin G, Chris L, Alberto M, Corey D, Michael P, Naila, Sam R, Joshua, Scott M, Rob H, Scott M, Louis M, John W, Alexis, Gilbert M, Rob W, Jessica M, Jules R, Jim L, David S, Scott R, Heather, Mike S, Pete H, Steve S, Lisa R, Kevin B, Aileen G, Michael J, Phillip L, Steven B, Mark R, Alan B, Craig B, Richard K, Joe R, David P, Justin, Tracy F, Thomas K, James C, Syamkumar M, Mark D, Bruce A, Tim Z, Linda C, The Tired Jedi, Bob C, Stephen A, James R, Allen E, Michael S, Sheryl, David W, Chris, Michael S, Erlend A, James D, Karl W, Edward K, Scott K, Vivek D, M0PPET, Brad, Azra K, Steve R, M D Malahy, Brian O, Alonna M, Joseph B, Anders J, Blaine, Ry Guy, and Phil!</p> <p>Hosted by <a href="https://pmsutter.com">Paul M. Sutter</a>.</p>]]></content:encoded>
      
      
      <enclosure url="https://dts.podtrac.com/redirect.mp3/pscrb.fm/rss/p/clrtpod.com/m/mgln.ai/e/35/traffic.libsyn.com/secure/askaspaceman/AAS283_11012026_AdBR14m38sTO14m44s.mp3?dest-id=234448" length="72970746" type="audio/mpeg" />
      <itunes:duration>28:48</itunes:duration>
      <itunes:explicit>false</itunes:explicit>
      
      
      <itunes:keywords />
      
      
      <itunes:episode>283</itunes:episode>
      
      
      <itunes:image href="https://static.libsyn.com/p/assets/c/d/f/c/cdfc0ae410c2ffbaa04421dee9605cbd/uaps_square.png" />
      
      
      <itunes:episodeType>full</itunes:episodeType>
      
      <itunes:author>Paul M. Sutter</itunes:author>
      
      
      

      <libsyn:item-id>43338674</libsyn:item-id>
      
      <libsyn:last-updated>2026-11-03T11:07:28Z</libsyn:last-updated>
      
      
      <libsyn:ad-markers>
        
        <libsyn:ad-marker type="pre" count="2" timestamp="0" />
        
        <libsyn:ad-marker type="mid" count="2" timestamp="882" />
        
        <libsyn:ad-marker type="post" count="4" timestamp="1728" />
        
      </libsyn:ad-markers>
      
    </item>
</channel>
</rss>
"""#

    static let prx = #"""
<?xml version="1.0" encoding="UTF-8"?>
<rss xmlns:atom="http://www.w3.org/2005/Atom" xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd" xmlns:media="http://search.yahoo.com/mrss/" xmlns:sy="http://purl.org/rss/1.0/modules/syndication/" xmlns:content="http://purl.org/rss/1.0/modules/content/" xmlns:podcast="https://podcastindex.org/namespace/1.0" version="2.0">
  <channel>
    <title>Darknet Diaries</title>
    <link>https://darknetdiaries.com/</link>
    <pubDate>Tue, 01 Dec 2026 08:00:00 -0000</pubDate>
    <lastBuildDate>Fri, 27 Nov 2026 20:32:26 -0000</lastBuildDate>
    <ttl>60</ttl>
    <language>en-us</language>
    <copyright>Jack Rhysider</copyright>
    <webMaster>help@prx.org (PRX)</webMaster>
    <description>
      <![CDATA[<p>Explore true stories of the dark side of the Internet with host Jack Rhysider as he takes you on a journey through the chilling world of hacking, data breaches, and cyber crime.</p><p>¿Hablas español? Escucha en español aquí ➔ <a href="https://darknetdiaries.com/es/">https://darknetdiaries.com/es/</a></p>]]>
    </description>
    <generator>PRX Feeder v1.0.0</generator>
    <docs>http://blogs.law.harvard.edu/tech/rss</docs>
    <image>
      <url>https://f.prxu.org/7057/images/18744d5d-8091-4bb8-b41a-1ed06efcd508/uploads_2F1562951997273-pdd2keiryql-99f75240ab90a579e25720d85d3057b2_2Fdarknet-diaries-rss.jpg</url>
      <title>Darknet Diaries</title>
      <link>https://darknetdiaries.com/</link>
      <width>1400</width>
      <height>1400</height>
      <description>True stories from the dark side of the Internet</description>
    </image>
    <atom:link href="https://podcast.darknetdiaries.com" rel="self" type="application/rss+xml"/>
    <atom:link href="https://pubsubhubbub.appspot.com/" rel="hub"/>
    <itunes:new-feed-url>https://podcast.darknetdiaries.com</itunes:new-feed-url>
    <itunes:author>Jack Rhysider</itunes:author>
    <itunes:type>episodic</itunes:type>
    <itunes:category text="Technology"/>
    <itunes:image href="https://f.prxu.org/7057/images/68ff605a-20f3-437f-9ba9-2d17316724b1/uploads_2F1562951997273-pdd2keiryql-99f75240ab90a579e25720d85d3057b2_2Fdarknet-diaries-rss.jpg"/>
    <itunes:explicit>false</itunes:explicit>
    <itunes:owner>
      <itunes:email>podcast@darknetdiaries.com</itunes:email>
      <itunes:name>Jack Rhysider</itunes:name>
    </itunes:owner>
    <itunes:subtitle>True stories from the dark side of the Internet</itunes:subtitle>
    <itunes:summary>
      <![CDATA[Explore true stories of the dark side of the Internet with host Jack Rhysider as he takes you on a journey through the chilling world of hacking, data breaches, and cyber crime.

¿Hablas español? Escucha en español aquí ➔ <a href="https://darknetdiaries.com/es/">https://darknetdiaries.com/es/</a>]]>
    </itunes:summary>
    <media:copyright>Jack Rhysider</media:copyright>
    <media:thumbnail url="https://f.prxu.org/7057/images/18744d5d-8091-4bb8-b41a-1ed06efcd508/uploads_2F1562951997273-pdd2keiryql-99f75240ab90a579e25720d85d3057b2_2Fdarknet-diaries-rss.jpg"/>
    <media:category scheme="http://www.itunes.com/dtds/podcast-1.0.dtd">Technology</media:category>
    <podcast:guid>ac631a54-a629-5367-a1a5-c2e2f7c25054</podcast:guid>
    <podcast:podping usesPodping="true"/>
    <podcast:locked>yes</podcast:locked>
    <item>
      <guid isPermaLink="false">prx_7057_55ef71d5-990a-4bc0-a958-52fc042d8f9a</guid>
      <title>183: S1REN</title>
      <pubDate>Tue, 01 Dec 2026 08:00:00 -0000</pubDate>
      <link>https://darknetdiaries.com/episode/183/</link>
      <description>
        <![CDATA[<p>S1REN breaks into some of the most secure places in the U.S., and companies pay her to do it. But sometimes the doors she opens lead to things she wishes she'd never seen.</p><p>S1REN's Personal Site: <a href="https://SirenSecurity.io/"><strong>SirenSecurity.io</strong></a></p><p>S1REN's Discord Server: <a href="https://discord.gg/BMe2zaNYDh"><strong>discord.gg/BMe2zaNYDh</strong></a></p><p><br></p><h3>Sponsors</h3><p>Support for this show comes from <a href="https://ramp.com/darknet"><strong>Ramp</strong></a>. Ramp is a financial operations platform bringing spending visibility and control to AI. With Ramp, you can see spending across AI providers and set real-time controls and guardrails by team and model. Stop guessing where your AI spend is going. Get started with Ramp. Learn more at <a href="https://ramp.com/darknet"><strong>ramp.com/darknet</strong></a>.<br><br>Support for this show comes from <a href="https://threatlocker.com/Darknet"><strong>ThreatLocker</strong></a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet"><strong>threatlocker.com/Darknet</strong></a>.<br><br>Support for this show comes from <a href="https://tracebit.com/darknet"><strong>Tracebit</strong></a>. Tracebit specializes in deception technology, designed to make your environment fight back against AI agents. Planting decoys across your cloud, fake credentials and secrets that nothing legitimate ever touches, the tools incorporate "digital bombs" designed to trip up, delay and disrupt AI hackers. Read the research at <a href="https://tracebit.com/darknet"><strong>tracebit.com/darknet</strong></a>.</p><p><a href="https://darknetdiaries.com/sponsors/"><strong>View all active sponsors.</strong></a><br><br></p><h3>Sources</h3><p>Full list of sources on the show page: <a href="https://darknetdiaries.com/episode/183/"><strong>https://darknetdiaries.com/episode/183/</strong></a></p>]]>
      </description>
      <enclosure url="https://www.podtrac.com/pts/redirect.mp3/dovetail.prxu.org/7057/55ef71d5-990a-4bc0-a958-52fc042d8f9a/darknet-diaries-ep183-s1ren.mp3" type="audio/mpeg" length="68444542"/>
      <itunes:title>S1REN</itunes:title>
      <itunes:explicit>true</itunes:explicit>
      <itunes:episodeType>full</itunes:episodeType>
      <itunes:season>1</itunes:season>
      <itunes:episode>183</itunes:episode>
      <itunes:duration>01:04:46</itunes:duration>
      <itunes:author>Jack Rhysider</itunes:author>
      <itunes:summary>
        <![CDATA[S1REN breaks into some of the most secure places in the U.S., and companies pay her to do it. But sometimes the doors she opens lead to things she wishes she'd never seen.

S1REN's Personal Site: <a href="https://SirenSecurity.io/">SirenSecurity.io</a>

S1REN's Discord Server: <a href="https://discord.gg/BMe2zaNYDh">discord.gg/BMe2zaNYDh</a>


Sponsors
Support for this show comes from <a href="https://ramp.com/darknet">Ramp</a>. Ramp is a financial operations platform bringing spending visibility and control to AI. With Ramp, you can see spending across AI providers and set real-time controls and guardrails by team and model. Stop guessing where your AI spend is going. Get started with Ramp. Learn more at <a href="https://ramp.com/darknet">ramp.com/darknet</a>.

Support for this show comes from <a href="https://threatlocker.com/Darknet">ThreatLocker</a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet">threatlocker.com/Darknet</a>.

Support for this show comes from <a href="https://tracebit.com/darknet">Tracebit</a>. Tracebit specializes in deception technology, designed to make your environment fight back against AI agents. Planting decoys across your cloud, fake credentials and secrets that nothing legitimate ever touches, the tools incorporate "digital bombs" designed to trip up, delay and disrupt AI hackers. Read the research at <a href="https://tracebit.com/darknet">tracebit.com/darknet</a>.

<a href="https://darknetdiaries.com/sponsors/">View all active sponsors.</a>

Sources
Full list of sources on the show page: <a href="https://darknetdiaries.com/episode/183/">https://darknetdiaries.com/episode/183/</a>]]>
      </itunes:summary>
      <itunes:image href="https://f.prxu.org/7057/55ef71d5-990a-4bc0-a958-52fc042d8f9a/images/65f40e12-e0d7-4eac-a782-f4a4ebfc119a/Ep183_S1REN_Square.jpg"/>
      <media:content fileSize="68444542" type="audio/mpeg" url="https://www.podtrac.com/pts/redirect.mp3/dovetail.prxu.org/7057/55ef71d5-990a-4bc0-a958-52fc042d8f9a/darknet-diaries-ep183-s1ren.mp3"/>
      <podcast:transcript type="text/vtt" url="https://f.prxu.org/7057/55ef71d5-990a-4bc0-a958-52fc042d8f9a/transcripts/68685d36-41e9-430e-bb92-009c5fe5e0a3/darknet-diaries-ep183-s1ren.vtt"/>
      <content:encoded>
        <![CDATA[<p>S1REN breaks into some of the most secure places in the U.S., and companies pay her to do it. But sometimes the doors she opens lead to things she wishes she'd never seen.</p><p>S1REN's Personal Site: <a href="https://SirenSecurity.io/"><strong>SirenSecurity.io</strong></a></p><p>S1REN's Discord Server: <a href="https://discord.gg/BMe2zaNYDh"><strong>discord.gg/BMe2zaNYDh</strong></a></p><p><br></p><h3>Sponsors</h3><p>Support for this show comes from <a href="https://ramp.com/darknet"><strong>Ramp</strong></a>. Ramp is a financial operations platform bringing spending visibility and control to AI. With Ramp, you can see spending across AI providers and set real-time controls and guardrails by team and model. Stop guessing where your AI spend is going. Get started with Ramp. Learn more at <a href="https://ramp.com/darknet"><strong>ramp.com/darknet</strong></a>.<br><br>Support for this show comes from <a href="https://threatlocker.com/Darknet"><strong>ThreatLocker</strong></a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet"><strong>threatlocker.com/Darknet</strong></a>.<br><br>Support for this show comes from <a href="https://tracebit.com/darknet"><strong>Tracebit</strong></a>. Tracebit specializes in deception technology, designed to make your environment fight back against AI agents. Planting decoys across your cloud, fake credentials and secrets that nothing legitimate ever touches, the tools incorporate "digital bombs" designed to trip up, delay and disrupt AI hackers. Read the research at <a href="https://tracebit.com/darknet"><strong>tracebit.com/darknet</strong></a>.</p><p><a href="https://darknetdiaries.com/sponsors/"><strong>View all active sponsors.</strong></a><br><br></p><h3>Sources</h3><p>Full list of sources on the show page: <a href="https://darknetdiaries.com/episode/183/"><strong>https://darknetdiaries.com/episode/183/</strong></a></p>]]>
      </content:encoded>
    </item>
<item>
      <guid isPermaLink="false">prx_7057_c0abbff3-ae98-4e23-a389-5ee0fd824f51</guid>
      <title>182: Blackshades</title>
      <pubDate>Tue, 03 Nov 2026 08:00:00 -0000</pubDate>
      <link>https://darknetdiaries.com/episode/182/</link>
      <description>
        <![CDATA[<p>What if you got infected by a friend who wanted to spy on you? This is the story of how BlackShades spread to more than half a million machines, and 97 people got arrested.<br><br></p><h3>Sponsors</h3><p>Support for this show comes from <a href="https://drata.com/darknetdiaries"><strong>Drata</strong></a>. Drata is the trust management platform that uses AI-driven automation to modernize governance, risk, and compliance, helping thousands of businesses stay audit-ready and scale securely. Learn more at <a href="https://drata.com/darknetdiaries"><strong>drata.com/darknetdiaries</strong></a>.<br><br>Support for this show comes from <a href="https://ramp.com/darknet"><strong>Ramp</strong></a>. Ramp is a financial operations platform bringing spending visibility and control to AI. With Ramp, you can see spending across AI providers and set real-time controls and guardrails by team and model. Stop guessing where your AI spend is going. Get started with Ramp. Learn more at <a href="https://ramp.com/darknet"><strong>ramp.com/darknet</strong></a>.<br><br>Support for this show comes from <a href="https://threatlocker.com/Darknet"><strong>ThreatLocker</strong></a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet"><strong>threatlocker.com/Darknet</strong></a><br><br><a href="https://darknetdiaries.com/sponsors/"><strong>View all active sponsors.</strong></a><br><br></p><h3>Sources</h3><p>Full list of sources on the show page: <a href="https://darknetdiaries.com/episode/182/"><strong>https://darknetdiaries.com/episode/182/</strong></a></p>]]>
      </description>
      <enclosure url="https://www.podtrac.com/pts/redirect.mp3/dovetail.prxu.org/7057/c0abbff3-ae98-4e23-a389-5ee0fd824f51/darknet-diaries-ep182-blackshades.mp3" type="audio/mpeg" length="39000166"/>
      <itunes:title>Blackshades</itunes:title>
      <itunes:explicit>true</itunes:explicit>
      <itunes:episodeType>full</itunes:episodeType>
      <itunes:season>1</itunes:season>
      <itunes:episode>182</itunes:episode>
      <itunes:duration>39:17</itunes:duration>
      <itunes:author>Jack Rhysider</itunes:author>
      <itunes:summary>
        <![CDATA[What if you got infected by a friend who wanted to spy on you? This is the story of how BlackShades spread to more than half a million machines, and 97 people got arrested.

Sponsors
Support for this show comes from <a href="https://drata.com/darknetdiaries">Drata</a>. Drata is the trust management platform that uses AI-driven automation to modernize governance, risk, and compliance, helping thousands of businesses stay audit-ready and scale securely. Learn more at <a href="https://drata.com/darknetdiaries">drata.com/darknetdiaries</a>.

Support for this show comes from <a href="https://ramp.com/darknet">Ramp</a>. Ramp is a financial operations platform bringing spending visibility and control to AI. With Ramp, you can see spending across AI providers and set real-time controls and guardrails by team and model. Stop guessing where your AI spend is going. Get started with Ramp. Learn more at <a href="https://ramp.com/darknet">ramp.com/darknet</a>.

Support for this show comes from <a href="https://threatlocker.com/Darknet">ThreatLocker</a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet">threatlocker.com/Darknet</a>

<a href="https://darknetdiaries.com/sponsors/">View all active sponsors.</a>

Sources
Full list of sources on the show page: <a href="https://darknetdiaries.com/episode/182/">https://darknetdiaries.com/episode/182/</a>]]>
      </itunes:summary>
      <itunes:image href="https://f.prxu.org/7057/c0abbff3-ae98-4e23-a389-5ee0fd824f51/images/2a7a8a4b-7f32-4d33-8c82-f624ac181eeb/Ep182_BlackshadesSquare.jpg"/>
      <media:content fileSize="39000166" type="audio/mpeg" url="https://www.podtrac.com/pts/redirect.mp3/dovetail.prxu.org/7057/c0abbff3-ae98-4e23-a389-5ee0fd824f51/darknet-diaries-ep182-blackshades.mp3"/>
      <podcast:transcript type="text/vtt" url="https://f.prxu.org/7057/c0abbff3-ae98-4e23-a389-5ee0fd824f51/transcripts/673ef6c8-d8e1-4f97-8c6a-d7ac2ca2401a/darknet-diaries-ep182-blackshades.vtt"/>
      <content:encoded>
        <![CDATA[<p>What if you got infected by a friend who wanted to spy on you? This is the story of how BlackShades spread to more than half a million machines, and 97 people got arrested.<br><br></p><h3>Sponsors</h3><p>Support for this show comes from <a href="https://drata.com/darknetdiaries"><strong>Drata</strong></a>. Drata is the trust management platform that uses AI-driven automation to modernize governance, risk, and compliance, helping thousands of businesses stay audit-ready and scale securely. Learn more at <a href="https://drata.com/darknetdiaries"><strong>drata.com/darknetdiaries</strong></a>.<br><br>Support for this show comes from <a href="https://ramp.com/darknet"><strong>Ramp</strong></a>. Ramp is a financial operations platform bringing spending visibility and control to AI. With Ramp, you can see spending across AI providers and set real-time controls and guardrails by team and model. Stop guessing where your AI spend is going. Get started with Ramp. Learn more at <a href="https://ramp.com/darknet"><strong>ramp.com/darknet</strong></a>.<br><br>Support for this show comes from <a href="https://threatlocker.com/Darknet"><strong>ThreatLocker</strong></a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet"><strong>threatlocker.com/Darknet</strong></a><br><br><a href="https://darknetdiaries.com/sponsors/"><strong>View all active sponsors.</strong></a><br><br></p><h3>Sources</h3><p>Full list of sources on the show page: <a href="https://darknetdiaries.com/episode/182/"><strong>https://darknetdiaries.com/episode/182/</strong></a></p>]]>
      </content:encoded>
    </item>
<item>
      <guid isPermaLink="false">prx_7057_88c4d72a-2377-4fef-9dac-3cd23529b881</guid>
      <title>181: Ricky</title>
      <pubDate>Tue, 20 Oct 2026 07:00:00 -0000</pubDate>
      <link>https://darknetdiaries.com/episode/181/</link>
      <description>
        <![CDATA[<p>Imagine driving down the road and your phone loses signal. Not just a lost signal, but it starts displaying SOS. Meaning no service configured at all. You can't make any calls, no data, no service. What goes through your head?<br><br>In this episode we hear from <a href="https://www.linkedin.com/in/ricky-handschumacher-903b43379"><strong>Ricky Handschumacher</strong></a> who learned how to slip inside a stranger’s phone, and would rummage through it looking for things he thought were valuable.</p><p>We also hear a story from <a href="https://www.linkedin.com/in/kreitzman"><strong>Mark Kreitzman</strong></a> who started <a href="https://www.efani.com/"><strong>Efani</strong></a> because of people like Ricky.</p><h3>Sponsors</h3><p>Support for this show comes from <a href="https://JoinDeleteMe.com/DarknetDiaries"><strong>DeleteMe</strong></a>. DeleteMe is a hands-free subscription service that will remove your personal information that’s being sold online to data brokers. Our mission is to provide everyone with the power to control their digital identity. We empower individuals and organizations to reclaim their privacy by removing personal data from online sources. For 20% off our privacy plans, please visit <a href="https://JoinDeleteMe.com/DarknetDiaries"><strong>JoinDeleteMe.com/DarknetDiaries</strong></a> and use code: “darknet” at checkout.</p><p>This show is brought to you by <a href="https://doppel.com/"><strong>Doppel</strong></a>. Doppel stops AI attacks with digital risk protection, human risk management, and email security on a unified social engineering defense platform. <a href="http://doppel.com/"><strong>doppel.com</strong></a></p><p>Support for this show comes from <a href="https://threatlocker.com/Darknet"><strong>ThreatLocker</strong></a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet"><strong>threatlocker.com/Darknet</strong></a>.</p><p><a href="https://darknetdiaries.com/sponsors/"><strong>View all active sponsors.</strong></a></p><h3>Sources</h3><ul>
<li><a href="https://www.youtube.com/watch?v=J7yLKVnQcNg&amp;t=7s"><strong>https://www.youtube.com/watch?v=J7yLKVnQcNg&amp;t=7s</strong></a></li>
<li><a href="https://www.wsj.com/tech/cybersecurity/getting-cheated-in-a-videogame-led-him-to-a-world-of-online-crime-874392e7"><strong>https://www.wsj.com/tech/cybersecurity/getting-cheated-in-a-videogame-led-him-to-a-world-of-online-crime-874392e7</strong></a></li>
<li><a href="https://darknetdiaries.com/transcript/118/"><strong>https://darknetdiaries.com/transcript/118/</strong></a></li>
<li><a href="https://whatismyipaddress.com/mobile-security-sim-swapping"><strong>https://whatismyipaddress.com/mobile-security-sim-swapping</strong></a></li>
</ul>]]>
      </description>
      <enclosure url="https://www.podtrac.com/pts/redirect.mp3/dovetail.prxu.org/7057/88c4d72a-2377-4fef-9dac-3cd23529b881/darknet-diaries-ep181-ricky.mp3" type="audio/mpeg" length="82508573"/>
      <itunes:title>Ricky</itunes:title>
      <itunes:explicit>true</itunes:explicit>
      <itunes:episodeType>full</itunes:episodeType>
      <itunes:season>1</itunes:season>
      <itunes:episode>181</itunes:episode>
      <itunes:duration>01:20:15</itunes:duration>
      <itunes:author>Jack Rhysider</itunes:author>
      <itunes:summary>
        <![CDATA[Imagine driving down the road and your phone loses signal. Not just a lost signal, but it starts displaying SOS. Meaning no service configured at all. You can't make any calls, no data, no service. What goes through your head?

In this episode we hear from <a href="https://www.linkedin.com/in/ricky-handschumacher-903b43379">Ricky Handschumacher</a> who learned how to slip inside a stranger’s phone, and would rummage through it looking for things he thought were valuable.

We also hear a story from <a href="https://www.linkedin.com/in/kreitzman">Mark Kreitzman</a> who started <a href="https://www.efani.com/">Efani</a> because of people like Ricky.
Sponsors
Support for this show comes from <a href="https://JoinDeleteMe.com/DarknetDiaries">DeleteMe</a>. DeleteMe is a hands-free subscription service that will remove your personal information that’s being sold online to data brokers. Our mission is to provide everyone with the power to control their digital identity. We empower individuals and organizations to reclaim their privacy by removing personal data from online sources. For 20% off our privacy plans, please visit <a href="https://JoinDeleteMe.com/DarknetDiaries">JoinDeleteMe.com/DarknetDiaries</a> and use code: “darknet” at checkout.

This show is brought to you by <a href="https://doppel.com/">Doppel</a>. Doppel stops AI attacks with digital risk protection, human risk management, and email security on a unified social engineering defense platform. <a href="http://doppel.com/">doppel.com</a>

Support for this show comes from <a href="https://threatlocker.com/Darknet">ThreatLocker</a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet">threatlocker.com/Darknet</a>.

<a href="https://darknetdiaries.com/sponsors/">View all active sponsors.</a>
Sources
<a href="https://www.youtube.com/watch?v=J7yLKVnQcNg&amp;t=7s">https://www.youtube.com/watch?v=J7yLKVnQcNg&amp;t=7s</a>
<a href="https://www.wsj.com/tech/cybersecurity/getting-cheated-in-a-videogame-led-him-to-a-world-of-online-crime-874392e7">https://www.wsj.com/tech/cybersecurity/getting-cheated-in-a-videogame-led-him-to-a-world-of-online-crime-874392e7</a>
<a href="https://darknetdiaries.com/transcript/118/">https://darknetdiaries.com/transcript/118/</a>
<a href="https://whatismyipaddress.com/mobile-security-sim-swapping">https://whatismyipaddress.com/mobile-security-sim-swapping</a>]]>
      </itunes:summary>
      <itunes:image href="https://f.prxu.org/7057/88c4d72a-2377-4fef-9dac-3cd23529b881/images/2e54d4f4-a6c2-4981-a0f0-610547e4fcbd/Ep181_Square.jpg"/>
      <media:content fileSize="82508573" type="audio/mpeg" url="https://www.podtrac.com/pts/redirect.mp3/dovetail.prxu.org/7057/88c4d72a-2377-4fef-9dac-3cd23529b881/darknet-diaries-ep181-ricky.mp3"/>
      <podcast:transcript type="text/plain" url="https://f.prxu.org/7057/88c4d72a-2377-4fef-9dac-3cd23529b881/transcripts/76181a27-1652-44c0-b992-27015ff89469/darknet-diaries-ep181-ricky.vtt"/>
      <content:encoded>
        <![CDATA[<p>Imagine driving down the road and your phone loses signal. Not just a lost signal, but it starts displaying SOS. Meaning no service configured at all. You can't make any calls, no data, no service. What goes through your head?<br><br>In this episode we hear from <a href="https://www.linkedin.com/in/ricky-handschumacher-903b43379"><strong>Ricky Handschumacher</strong></a> who learned how to slip inside a stranger’s phone, and would rummage through it looking for things he thought were valuable.</p><p>We also hear a story from <a href="https://www.linkedin.com/in/kreitzman"><strong>Mark Kreitzman</strong></a> who started <a href="https://www.efani.com/"><strong>Efani</strong></a> because of people like Ricky.</p><h3>Sponsors</h3><p>Support for this show comes from <a href="https://JoinDeleteMe.com/DarknetDiaries"><strong>DeleteMe</strong></a>. DeleteMe is a hands-free subscription service that will remove your personal information that’s being sold online to data brokers. Our mission is to provide everyone with the power to control their digital identity. We empower individuals and organizations to reclaim their privacy by removing personal data from online sources. For 20% off our privacy plans, please visit <a href="https://JoinDeleteMe.com/DarknetDiaries"><strong>JoinDeleteMe.com/DarknetDiaries</strong></a> and use code: “darknet” at checkout.</p><p>This show is brought to you by <a href="https://doppel.com/"><strong>Doppel</strong></a>. Doppel stops AI attacks with digital risk protection, human risk management, and email security on a unified social engineering defense platform. <a href="http://doppel.com/"><strong>doppel.com</strong></a></p><p>Support for this show comes from <a href="https://threatlocker.com/Darknet"><strong>ThreatLocker</strong></a>. ThreatLocker is a Zero Trust Platform that gives organizations control over what can run and what users and devices can access. It combines prevention with real time detection and automated response, helping security teams stop unauthorized activity and quickly contain compromised machines. Learn how ThreatLocker can strengthen your defenses at <a href="https://threatlocker.com/Darknet"><strong>threatlocker.com/Darknet</strong></a>.</p><p><a href="https://darknetdiaries.com/sponsors/"><strong>View all active sponsors.</strong></a></p><h3>Sources</h3><ul>
<li><a href="https://www.youtube.com/watch?v=J7yLKVnQcNg&amp;t=7s"><strong>https://www.youtube.com/watch?v=J7yLKVnQcNg&amp;t=7s</strong></a></li>
<li><a href="https://www.wsj.com/tech/cybersecurity/getting-cheated-in-a-videogame-led-him-to-a-world-of-online-crime-874392e7"><strong>https://www.wsj.com/tech/cybersecurity/getting-cheated-in-a-videogame-led-him-to-a-world-of-online-crime-874392e7</strong></a></li>
<li><a href="https://darknetdiaries.com/transcript/118/"><strong>https://darknetdiaries.com/transcript/118/</strong></a></li>
<li><a href="https://whatismyipaddress.com/mobile-security-sim-swapping"><strong>https://whatismyipaddress.com/mobile-security-sim-swapping</strong></a></li>
</ul>]]>
      </content:encoded>
    </item>
</channel>
</rss>
"""#

}
