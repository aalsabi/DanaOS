'use strict';
const $ = s => document.querySelector(s);
const root = document.documentElement;
const repo = 'https://github.com/aalsabi/DanaOS';
const en = {
  home:'Overview', project:'Project', updates:'Updates', release:'Development build',
  title:'DanaOS', lede:'A desktop for Arabic and English, built on Debian 13 with apps that follow your language and layout.',
  github:'View on GitHub', packages:'Update packages', explore:'Explore the project',
  map:'Inside DanaOS', mapdesc:'Explore each component on GitHub or download the source to build and test it yourself.',
  zip:'Get source ZIP', copy:'Copy command', build:'Build guide', results:'Test results',
  updatesTitle:'Desktop updates', updatesDesc:'Nine desktop packages for the DanaOS development environment, distributed through an APT repository signed with the project’s development key.',
  feed:'Update repository',show:'Browse all nine packages',key:'Signing key fingerprint',
  notice:'Source code and update packages are available here. The installation ISO is not published.',
  issues:'Report an issue',credits:'Credits and licenses'
};
const elements = [...document.querySelectorAll('[data-i]')];
const ar = Object.fromEntries(elements.map(el=>[el.dataset.i,el.textContent]));
const items = [
  ['apps','Apps','التطبيقات','Applications'],
  ['files','Delver','الملفات','Files'],
  ['settings','Settings','اللغة والمنطقة','Language & Region'],
  ['translate','Preview','الترجمة دون إنترنت','Offline translation'],
  ['appearance','Notes','المظهر','Appearance']
];
const folders = [
  ['kit','Apps','مكتبة DanaKit','DanaKit library'],
  ['apps','Notes','التطبيقات','Applications'],
  ['shell','Delver','سطح المكتب','Desktop shell'],
  ['session','Settings','الجلسة والمثبّت','Session and installer'],
  ['tools','Software','أدوات البناء','Build tools'],
  ['tests','Preview','الاختبارات','Tests']
];
const packages = [
 ['dana-desktop','سطح المكتب','Desktop'],
 ['dana-apps','التطبيقات','Applications'],
 ['dana-shell','شريط القوائم والدوك','Menu bar and dock'],
 ['dana-session','الجلسة والمثبّت','Session and installer'],
 ['dana-login','تسجيل الدخول','Login'],
 ['dana-lock','قفل الشاشة','Screen lock'],
 ['dana-compat','توافق التطبيقات','App compatibility'],
 ['libdanakit1','مكتبة DanaKit','DanaKit runtime'],
 ['libdanakit-dev','أدوات تطوير DanaKit','DanaKit development']
];
const dialog=$('dialog'),lang=$('#language'),theme=$('#theme');
const tr=(a,b)=>english?b:a;
const label=(el,text)=>{el.setAttribute('aria-label',text);el.title=text};
const url=new URL(location.href);
let english=url.searchParams.get('lang')==='en';
let night=false,selected=0,behind=1;
try{night=localStorage.getItem('dana-color')==='dark'}catch{}
const buttons=items.map(([key,icon],index)=>{
  const b=document.createElement('button');
  b.type='button';
  if(key==='appearance') {
    b.innerHTML='<svg class="swatch" viewBox="0 0 48 48" aria-hidden="true"><rect width="48" height="48" rx="11" fill="#6459c5" stroke="none"/><circle cx="24" cy="24" r="16" fill="#222049" stroke="white" stroke-width="2.3"/><path d="M24 9a15 15 0 0 0 0 30Z" fill="white" stroke="none"/></svg>';
  }else b.innerHTML='<img src="img/'+icon+'.png" alt="">';
  b.onclick=()=>index===selected?openView():select(index);
  $('#dock').append(b);
  return b;
});
function select(n){
  behind=selected;
  selected=(n+items.length)%items.length;
  renderGallery();
}
function renderGallery(){
  const caption=i=>tr(items[i][2],items[i][3]);
  const file=i=>{
    const key=items[i][0];
    if(key==='apps'&&night&&!english)return 'img/dark.png';
    return 'img/'+key+(i<3?tr('-ar','-en'):'')+'.png';
  };
  for(const [side,i] of [['back',behind],['front',selected]]){
    const win=$('.'+side);
    win.className='window '+side+' '+items[i][0];
    const image=win.querySelector('img');
    image.src=file(i);
    image.alt=caption(i);
    label(win,(side==='front'?tr('تكبير لقطة ','Enlarge '):tr('عرض ','Show '))+caption(i));
  }
  buttons.forEach((b,i)=>{
    label(b,caption(i));b.setAttribute('aria-pressed',String(i===selected));
  });
  $('.caption').textContent=caption(selected);
  $('.name').textContent=caption(selected);
  if(dialog.open){
    $('#full').src=file(selected);$('#full').alt=caption(selected);
    dialog.setAttribute('aria-label',caption(selected));
  }
}
function openView(){
  dialog.showModal();
  renderGallery();
}
$('.front').onclick=openView;
$('.back').onclick=()=>select(behind);
$('#dismiss').onclick=()=>dialog.close();
$('#prev').onclick=()=>select(selected-1);
$('#next').onclick=()=>select(selected+1);
dialog.addEventListener('keydown',e=>{
  if(e.key==='ArrowRight')select(selected+1);
  if(e.key==='ArrowLeft')select(selected-1);
});
dialog.addEventListener('click',e=>{
  if(e.target===dialog)dialog.close();
});
function render(){
  root.lang=english?'en':'ar';
  root.dir=english?'ltr':'rtl';
  root.classList.toggle('night',night);
  document.title=tr('دانة · سطح مكتب بالعربية والإنجليزية','DanaOS · Arabic and English desktop');
  for(const el of elements)el.textContent=(english?en:ar)[el.dataset.i];
  lang.lang=tr('en','ar');lang.dir=tr('ltr','rtl');
  lang.querySelector('span').textContent=tr('English','العربية');
  label(theme,night?tr('المظهر الفاتح','Light theme'):tr('المظهر الداكن','Dark theme'));
  theme.querySelector('use').setAttribute('href',night?'#sun':'#moon');
  label($('#prev'),tr('الصورة السابقة','Previous image'));
  label($('#next'),tr('الصورة التالية','Next image'));
  label($('#dismiss'),tr('إغلاق','Close'));
  $('.stage').setAttribute('aria-label',tr('لقطات من دانة','DanaOS screenshots'));
  $('#folders').innerHTML=folders.map(([path,icon,a,b])=>
    '<a class="module" href="'+repo+'/tree/main/'+path+'"><img loading="lazy" width="48" height="48" src="img/'+icon+'.png" alt=""><span><strong>'+tr(a,b)+'</strong><code dir="ltr">'+path+'/</code></span><svg><use href="#arrow"/></svg></a>').join('');
  $('#downloads').innerHTML=packages.map(([key,a,b])=>
    '<a class="pkg" href="https://raw.githubusercontent.com/aalsabi/DanaOS/5e07f9386a70d3d6015e10a6cedeab13d8e4c170/pool/main/'+key+'_1.0.0~rebuild11_amd64.deb"><span><strong>'+tr(a,b)+'</strong><bdi>'+key+'</bdi></span><svg><use href="#down"/></svg></a>').join('');
  $('#guide').href=repo+'/blob/main/docs/BUILD.md'+tr('#ar','#en');
  renderGallery();
}
lang.onclick=()=>{
  english=!english;
  const next=new URL(location.href);next.searchParams.set('lang',english?'en':'ar');
  try{history.replaceState(null,'',next)}catch{}
  render();
};
theme.onclick=()=>{
  night=!night;
  try{localStorage.setItem('dana-color',night?'dark':'light')}catch{}
  render();
};
let copied;
$('#copy').onclick=async()=>{
  const code=$('.clone code');
  const btn=$('#copy');
  try{
    await navigator.clipboard.writeText(code.textContent);
    btn.querySelector('span').textContent=tr('تم النسخ','Copied');
    btn.classList.add('copied');
  }catch{
    const r=document.createRange();r.selectNodeContents(code);
    const selection=window.getSelection();selection.removeAllRanges();selection.addRange(r);
    btn.querySelector('span').textContent=tr('انسخ النص المحدد','Copy selected text');
  }
  clearTimeout(copied);
  copied=setTimeout(()=>{btn.classList.remove('copied');btn.querySelector('span').textContent=tr('نسخ الأمر','Copy command')},2400);
};
render();
