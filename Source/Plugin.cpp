#include <juce_audio_utils/juce_audio_utils.h>
#include <BinaryData.h>
#include "SpaceEngine.h"

using namespace juce;
using namespace space;
static constexpr int presetCount=50;
static constexpr std::array<const char*, 5> categories{{"Vocal depth","Orchestral halls","Pad diffusion","Impact tails","Distant atmospheres"}};
static constexpr std::array<const char*,10> variations{{"Intimate","Studio","Chamber","Wide","Late","Velvet","Bloom","Distant","Vast","Immersive"}};

static String presetName(int index) {
 if(index==0)return "SIGNATURE START";
 return String(categories[size_t(index/10)])+" / "+variations[size_t(index%10)];
}
static Values presetValues(int index) {
 auto v=defaults();
 if(index==0)return v;
 int family=index/10, variation=index%10;
 static constexpr float bases[5][4]={{25,1.3f,25,18},{50,2.4f,42,26},{62,4.0f,68,35},{55,2.8f,58,27},{68,5.0f,64,43}};
 const auto& base=bases[family];
 v[Size]=std::min(100.f,base[0]+3.f*variation);
 v[Decay]=base[1]+(.25f+family*.29f)*variation;
 v[EarlyLate]=std::min(95.f,base[2]+2.9f*variation);
 v[Mix]=base[3]+3.f*variation;
 v[Density]=52.f+5.f*family+2.5f*variation;
 v[Distance]=13.f+8.f*family+4.f*variation;
 v[Width]=62.f+3.5f*family+2.5f*variation;
 v[Damping]=30.f+6.f*family+3.f*variation;
 v[Modulation]=9.f+7.f*family+2.6f*variation;
 v[PreDelay]=10.f+6.f*family+variation*4.f;
 return v;
}

class DeepSpace final : public AudioProcessor {
 static AudioProcessorValueTreeState::ParameterLayout parameters() {
   AudioProcessorValueTreeState::ParameterLayout layout;
   for(size_t i=0;i<specs.size();++i) {
     auto s=specs[i];
     if(i==Freeze||i==Bypass)
       layout.add(std::make_unique<AudioParameterBool>(ParameterID{s.id,1},s.label,false));
     else
       layout.add(std::make_unique<AudioParameterFloat>(ParameterID{s.id,1},s.label,
         NormalisableRange<float>(s.min,s.max,i==Decay?.01f:.1f),s.initial,
         AudioParameterFloatAttributes().withLabel(s.unit)));
   }
   return layout;
 }
 Engine engine;
 std::atomic<int> selected{0};
 std::array<std::atomic<float>*,Count> values{};
 Values read() const {
   Values p{};
   for(size_t i=0;i<values.size();++i)p[i]=values[i]->load(std::memory_order_relaxed);
   return p;
 }
public:
 AudioProcessorValueTreeState state{*this,nullptr,"DeepSpaceState",parameters()};
 std::atomic<float> correlation{0},bassLevel{0};
 std::atomic<bool> wetActive{false};
 DeepSpace():AudioProcessor(BusesProperties().withInput("Input",AudioChannelSet::stereo(),true)
                                             .withOutput("Output",AudioChannelSet::stereo(),true)) {
   for(size_t i=0;i<values.size();++i)values[i]=state.getRawParameterValue(specs[i].id);
 }
 const String getName() const override { return "DEEP SPACE"; }
 bool acceptsMidi() const override { return false; }
 bool producesMidi() const override { return false; }
 bool isMidiEffect() const override { return false; }
 double getTailLengthSeconds() const override { return read()[Freeze]>.5f?120.:32.; }
 AudioProcessorParameter* getBypassParameter() const override { return state.getParameter("bypass"); }
 bool isBusesLayoutSupported(const BusesLayout& l) const override {
   auto out=l.getMainOutputChannelSet();
   return out==l.getMainInputChannelSet()&&(out==AudioChannelSet::mono()||out==AudioChannelSet::stereo());
 }
 void prepareToPlay(double rate,int) override {
   engine.prepare(rate,read());correlation.store(0);bassLevel.store(0);wetActive.store(false);
 }
 void releaseResources() override {}
 void processBlock(AudioBuffer<float>& audio,MidiBuffer&) override { render(audio,false); }
 void processBlockBypassed(AudioBuffer<float>& audio,MidiBuffer&) override { render(audio,true); }
 void render(AudioBuffer<float>& audio,bool hostBypassed) {
   ScopedNoDenormals noDenormals;
   if(audio.getNumChannels()==0||audio.getNumSamples()==0)return;
   auto settings=read();
   if(hostBypassed)settings[Bypass]=1;
   engine.set(settings);
   auto* l=audio.getWritePointer(0);
   auto* r=audio.getNumChannels()>1?audio.getWritePointer(1):nullptr;
   double energyL=0,energyR=0,product=0,low=0;
   for(int i=0;i<audio.getNumSamples();++i) {
     auto s=engine.process(l[i],r?r[i]:l[i]);
     l[i]=r?s.left:(s.left+s.right)*.5f;
     if(r)r[i]=s.right;
     energyL+=double(s.wetLeft)*s.wetLeft;
     energyR+=double(s.wetRight)*s.wetRight;
     product+=double(s.wetLeft)*s.wetRight;
     low+=double(s.lowLeft)*s.lowLeft+double(s.lowRight)*s.lowRight;
   }
   bool active=settings[Bypass]<.5f&&(energyL+energyR)>1.e-9;
   wetActive.store(active,std::memory_order_relaxed);
   correlation.store(active?float(std::clamp(product/std::sqrt(std::max(1.e-20,energyL*energyR)),-1.,1.)):0.f,std::memory_order_relaxed);
   bassLevel.store(active?float(std::sqrt(low/(2*audio.getNumSamples()))):0.f,std::memory_order_relaxed);
 }
 int getNumPrograms() override { return presetCount; }
 int getCurrentProgram() override { return selected.load(); }
 const String getProgramName(int i) override { return presetName(jlimit(0,presetCount-1,i)); }
 void changeProgramName(int,const String&) override {}
 void setCurrentProgram(int i) override {
   if(i<0||i>=presetCount)return;
   selected.store(i);
   const auto p=presetValues(i);
   for(size_t k=0;k<Bypass;++k) {
     auto* param=state.getParameter(specs[k].id);
     param->setValueNotifyingHost(param->convertTo0to1(p[k]));
   }
 }
 bool isModified() const {
   auto p=presetValues(selected.load()),actual=read();
   for(size_t i=0;i<Bypass;++i)if(std::abs(p[i]-actual[i])>.051f)return true;
   return false;
 }
 void getStateInformation(MemoryBlock& data) override {
   auto tree=state.copyState();tree.setProperty("program",selected.load(),nullptr);
   if(auto xml=tree.createXml())copyXmlToBinary(*xml,data);
 }
 void setStateInformation(const void* data,int bytes) override {
   if(auto xml=getXmlFromBinary(data,bytes)) {
     if(!xml->hasTagName("DeepSpaceState"))return;
     auto tree=ValueTree::fromXml(*xml);
     selected.store(jlimit(0,presetCount-1,int(tree.getProperty("program",0))));
     state.replaceState(tree);
   }
 }
 bool hasEditor() const override { return true; }
 AudioProcessorEditor* createEditor() override;
};

static const Colour ink(0xffeef0ff),steel(0xff7280ae);
class LongTailLook final : public LookAndFeel_V4 {
public:
 LongTailLook() {
   setColour(TextButton::textColourOffId,ink);
   setColour(TextButton::textColourOnId,ink);
   setColour(ToggleButton::textColourId,ink);
   setColour(ToggleButton::tickColourId,Colour(0xffc7d0ff));
   setColour(Slider::trackColourId,Colour(0xffc2cbff));
   setColour(Slider::thumbColourId,Colour(0xffc2c9e6));
 }
 void drawButtonBackground(Graphics& g,Button& button,const Colour&,bool hovered,bool down) override {
   const auto r=button.getLocalBounds().toFloat().reduced(.8f);
   const auto top=down?Colour(0xff0a1028):hovered?Colour(0xff3d4875):Colour(0xff2b345d);
   g.setGradientFill(ColourGradient(top,r.getTopLeft(),Colour(0xff11162c),r.getBottomLeft(),false));
   g.fillRoundedRectangle(r,4);
   g.setColour(button.hasKeyboardFocus(false)?ink:steel);
   g.drawRoundedRectangle(r,4,1);
 }
 void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float start,float end,Slider& slider) override {
   auto box=Rectangle<float>(float(x),float(y),float(w),float(h));
   auto c=box.getCentre();
   float d=float(jmin(w,h)), r=.45f*d, theta=start+(end-start)*pos;
   Path ring;ring.addCentredArc(c.x,c.y,r,r,0,start,end,true);
   g.setColour(Colour(0xff3d466c));g.strokePath(ring,PathStrokeType(d*.075f));
   if(pos>0.f){
     Path arc;arc.addCentredArc(c.x,c.y,r,r,0,start,theta,true);
     g.setColour(Colour(0xff9caeff).withAlpha(.23f));g.strokePath(arc,PathStrokeType(d*.15f));
     g.setColour(Colour(0xffe6ebff));g.strokePath(arc,PathStrokeType(d*.063f));
   }
   auto face=box.withSizeKeepingCentre(.75f*d,.75f*d);
   g.setGradientFill(ColourGradient(Colour(0xff717995),c.x-d*.23f,c.y-d*.35f,Colour(0xff151929),c.x+d*.22f,c.y+d*.33f,false));
   g.fillEllipse(face);g.setColour(steel);g.drawEllipse(face,1.f);
   g.setColour(Colour(0xffa4aecb).withAlpha(.35f));g.drawEllipse(face.reduced(d*.045f),1.f);
   g.setColour(Colour(0xff11192c).withAlpha(.6f));g.drawEllipse(face.reduced(d*.023f),1.f);
   auto a=c.getPointOnCircumference(d*.24f,theta),b=c.getPointOnCircumference(d*.35f,theta);
   g.setColour(ink);g.drawLine(Line<float>(a,b),jmax(1.4f,d*.035f));
   if(slider.hasKeyboardFocus(false)){g.setColour(Colours::white);g.drawEllipse(box.reduced(1),1);}
 }
 void drawLinearSlider(Graphics& g,int x,int y,int width,int height,float position,float,float,
                       Slider::SliderStyle,Slider& slider) override {
   const float cx=x+width*.5f, top=y+getSliderThumbRadius(slider), bottom=y+height-getSliderThumbRadius(slider);
   g.setColour(Colour(0xff050815));g.fillRoundedRectangle(cx-9,top,18,bottom-top,6);
   g.setColour(steel);g.drawRoundedRectangle(cx-9,top,18,bottom-top,6,1);
   g.setColour(Colour(0xffbbc7ff));g.fillRoundedRectangle(cx-4,position,8,jmax(0.f,bottom-position),4);
   Rectangle<float> thumb(cx-18,position-8,36,16);
   g.setGradientFill(ColourGradient(Colour(0xffedf1ff),thumb.getTopLeft(),Colour(0xff8995bf),thumb.getBottomRight(),false));
   g.fillRoundedRectangle(thumb,4);
   g.setColour(Colour(0xff242e56));
   for(float offset:{-3.f,0.f,3.f})g.drawHorizontalLine(roundToInt(position+offset),cx-12,cx+12);
   if(slider.hasKeyboardFocus(false)){g.setColour(Colours::white);g.drawRoundedRectangle(thumb,4,1);}
 }
};

class Editor final : public AudioProcessorEditor,private Timer {
 DeepSpace& proc;
 LongTailLook look;
 TooltipWindow tips{this,600};
 Image background=ImageFileFormat::loadFrom(BinaryData::long_tail_panel_png,BinaryData::long_tail_panel_pngSize);
 std::array<Slider,Count> controls;
 std::array<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>,Count> attach;
 TextButton freeze, bypass, previous{"<"}, next{">"}, preset, save{"SAVE"};
 std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> freezeBinding,bypassBinding;
 std::unique_ptr<FileChooser> fileChooser;
 float displayedCorr=0,displayedBass=0;
 static constexpr std::array<Param,10> order{{Decay,EarlyLate,Density,Modulation,PreDelay,Damping,Width,Distance,Freeze,Mix}};
 void timerCallback() override {
   displayedCorr+=.25f*(proc.correlation.load()-displayedCorr);
   displayedBass+=.25f*(proc.bassLevel.load()-displayedBass);
   preset.setButtonText(proc.getProgramName(proc.getCurrentProgram())+(proc.isModified()?" *  ▾":"  ▾"));
   freeze.setButtonText(freeze.getToggleState()?"ON":"OFF");
   bypass.setButtonText(bypass.getToggleState()?"BYPASS ON":"BYPASS OFF");
   repaint();
 }
 void userPreset(bool saving) {
   fileChooser=std::make_unique<FileChooser>(saving?"Save DEEP SPACE preset":"Open DEEP SPACE preset",
     File::getSpecialLocation(File::userDocumentsDirectory),"*.deepspace");
   auto safe=Component::SafePointer<Editor>(this);
   fileChooser->launchAsync((saving?FileBrowserComponent::saveMode|FileBrowserComponent::warnAboutOverwriting:
     FileBrowserComponent::openMode)|FileBrowserComponent::canSelectFiles,[safe,saving](const FileChooser& picker){
       if(!safe||picker.getResult()==File{})return;
       MemoryBlock data;
       if(saving){
         safe->proc.getStateInformation(data);
         if(!picker.getResult().withFileExtension("deepspace").replaceWithData(data.getData(),data.getSize()))
           AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon,"DEEP SPACE","Could not save this preset.");
       }else{
         auto file=picker.getResult();
         if(file.getSize()<1024*1024&&file.loadFileAsData(data))safe->proc.setStateInformation(data.getData(),int(data.getSize()));
       }
   });
 }
 void showPresets() {
   PopupMenu menu;
   for(int family=0;family<5;++family){
     PopupMenu group;
     for(int i=family*10;i<(family+1)*10;++i)group.addItem(i+1,presetName(i),true,i==proc.getCurrentProgram());
     menu.addSubMenu(categories[size_t(family)],group);
   }
   menu.addSeparator();menu.addItem(100,"Load user preset");menu.addItem(101,"Save user preset");
   auto safe=Component::SafePointer<Editor>(this);
   menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&preset),[safe](int id){
     if(!safe)return;
     if(id>0&&id<=presetCount)safe->proc.setCurrentProgram(id-1);
     if(id==100||id==101)safe->userPreset(id==101);
   });
 }
 void text(Graphics& g,String value,Rectangle<int> r,float font) {
   g.setColour(ink);g.setFont(font);g.drawFittedText(value,r,Justification::centred,1);
 }
 String valueFor(Param id) const {
   double v=controls[size_t(id)].getValue();
   return String(v,id==Decay?1:0)+(id==Decay?" s":id==PreDelay?" ms":"%");
 }
public:
 explicit Editor(DeepSpace& p):AudioProcessorEditor(p),proc(p) {
   setLookAndFeel(&look);
   for(size_t i=0;i<Bypass;++i) {
     if(i==Freeze)continue;
     auto& s=controls[i];auto spec=specs[i];
     s.setSliderStyle(i==Size?Slider::LinearVertical:Slider::RotaryVerticalDrag);
     s.setRotaryParameters(degreesToRadians(225.f),degreesToRadians(495.f),true);
     s.setTextBoxStyle(Slider::NoTextBox,false,0,0);
     s.setDoubleClickReturnValue(true,spec.initial);s.setWantsKeyboardFocus(true);
     s.setName(spec.label);s.setTitle(spec.label);s.setTooltip(spec.label);
     s.setTextValueSuffix(String(" ")+spec.unit);
     addAndMakeVisible(s);
     attach[i]=std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p.state,spec.id,s);
   }
   for(auto* b:{&freeze,&bypass,&previous,&next,&preset,&save})addAndMakeVisible(b);
   freeze.setTitle("Freeze");bypass.setTitle("Bypass");preset.setTitle("Preset browser");save.setTitle("Save user preset");
   previous.setTitle("Previous preset");next.setTitle("Next preset");
   freeze.setClickingTogglesState(true);bypass.setClickingTogglesState(true);
   freezeBinding=std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.state,"freeze",freeze);
   bypassBinding=std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.state,"bypass",bypass);
   previous.onClick=[this]{proc.setCurrentProgram((proc.getCurrentProgram()+presetCount-1)%presetCount);};
   next.onClick=[this]{proc.setCurrentProgram((proc.getCurrentProgram()+1)%presetCount);};
   preset.onClick=[this]{showPresets();};save.onClick=[this]{userPreset(true);};
   setResizable(true,true);setResizeLimits(640,400,1600,1000);getConstrainer()->setFixedAspectRatio(1.6);setSize(960,600);
   timerCallback();startTimerHz(30);
 }
 ~Editor() override { stopTimer();setLookAndFeel(nullptr); }
 void resized() override {
   const float scale=getWidth()/768.f;
   auto place=[scale](Component& c,int x,int y,int w,int h) { c.setBounds(Rectangle<float>(float(x),float(y),float(w),float(h)).transformedBy(AffineTransform::scale(scale)).toNearestInt()); };
   place(controls[Size],681,101,44,284);
   for(int i=0;i<int(order.size());++i) {
     int x=13+64*i;
     if(order[size_t(i)]==Freeze)place(freeze,x+4,331,54,23);
     else place(controls[size_t(order[size_t(i)])],x+4,310,54,57);
   }
   place(preset,82,421,282,29);place(previous,380,421,39,29);place(next,425,421,39,29);
   place(save,472,421,68,29);place(bypass,586,421,150,29);
 }
 void paint(Graphics& g) override {
   g.fillAll(Colour(0xff10132c));
   g.addTransform(AffineTransform::scale(getWidth()/768.f));
   if(background.isValid())g.drawImage(background,Rectangle<float>(0,0,768,480));
   g.setColour(steel);g.drawRoundedRectangle(1,1,766,478,12,1.4f);
   text(g,"D. A  PRODUCTION",{18,24,189,25},14);
   text(g,"D E E P   S P A C E",{240,8,382,32},27);
   text(g,"A L G O R I T H M I C   R E V E R B",{240,40,382,16},11);
   text(g,"SIZE",{660,22,101,26},21);text(g,valueFor(Size),{660,49,101,42},34);
   const float scale=getWidth()/768.f;
   const float thumb=float(look.getSliderThumbRadius(controls[Size]))/scale;
   for(int i=0;i<=10;++i){
     int y=roundToInt(101+thumb+(284-2*thumb)*(1-i*.1f));
     g.setColour(ink);g.drawHorizontalLine(y,721,728);
     text(g,String(i*10)+"%",{730,y-6,32,12},9);
   }
   g.setColour(steel.withAlpha(.7f));g.drawVerticalLine(656,14,390);g.drawHorizontalLine(282,13,649);
   g.drawHorizontalLine(402,13,754);text(g,"PRESET",{21,421,55,29},11);
   for(int i=0;i<int(order.size());++i) {
     auto id=order[size_t(i)];int x=13+64*i;
     text(g,specs[size_t(id)].label,{x,290,64,17},id==Modulation?8.5f:10.f);
     if(id!=Freeze)text(g,valueFor(id),{x,371,64,17},13);
   }
   drawDisplays(g);
 }
 void drawDisplays(Graphics& g) {
   const char* names[]={"EARLY REFLECTIONS","DECAY ENVELOPE","STEREO CORRELATION","LOW-BAND WET"};
   for(int i=0;i<4;++i){
     int x=13+162*i;
     g.setColour(Colour(0xe60b1027));g.fillRoundedRectangle(float(x),204,157,66,5);
     g.setColour(steel);g.drawRoundedRectangle(float(x),204,157,66,5,1);
     text(g,names[i],{x+2,207,153,14},10);
   }
   text(g,"MODEL",{18,252,36,12},7);text(g,"MODEL",{180,252,36,12},7);
   float density=float(controls[Density].getValue())/100.f;
   g.setColour(Colour(0xffc6d2ff));
   for(int i=0;i<8;++i) {
     float x=26+float(i)*(10+float(controls[Size].getValue())*.06f);
     float height=28.f*(1-.09f*float(i))*(i<3?1.f:density);
     g.drawLine(x,251,x,251-height,1.3f);
   }
   Path envelope;
   for(int i=0;i<=135;++i){
     float v=std::pow(10.f,-3.f*(i/135.f)*6.f/float(controls[Decay].getValue()));
     if(i==0)envelope.startNewSubPath(184,250-26*v);else envelope.lineTo(float(184+i),250-26*v);
   }
   g.strokePath(envelope,PathStrokeType(1.3f));
   for(int i=0;i<2;++i){
     int x=349+162*i;
     g.setColour(Colour(0xff252d4a));g.fillRoundedRectangle(float(x),232,133,7,3);
     g.setColour(Colour(0xffb6c8ff));
     if(i==0&&proc.wetActive.load()){
       float w=displayedCorr*66;
       g.fillRect(float(x+66)+jmin(0.f,w),232.f,std::abs(w),7.f);
     }else if(i==1&&proc.wetActive.load()) {
       float db=Decibels::gainToDecibels(displayedBass,-60.f);
       g.fillRect(float(x),232.f,133*jlimit(0.f,1.f,(db+60.f)/60.f),7.f);
     }
     String label=proc.wetActive.load()?(i==0?String(displayedCorr,2):String(Decibels::gainToDecibels(displayedBass,-60.f),1)+" dBFS"):"IDLE";
     text(g,label,{x,245,133,13},9);
   }
 }
};
AudioProcessorEditor* DeepSpace::createEditor(){return new Editor(*this);}
AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new DeepSpace();}
