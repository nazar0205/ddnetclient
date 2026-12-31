// Generated into menus_settings.cpp by obsidian.py. The only source of
// defaults and ranges remains settings.py. No simulation or physics code here.
void CMenus::RenderSettingsAvoid(CUIRect MainView)
{
	struct Setting
	{
		const char *m_Title, *m_Command, *m_English, *m_Russian;
		int *m_pValue, m_Default, m_Min, m_Max, m_Page;
		bool m_Profile;
	};
	static const Setting aSettings[]={
		@ROWS@
	};
	struct Bind
	{
		const char *m_Title, *m_Command;
		int *m_pValue, m_On;
	};
	static const Bind aBinds[]={
		@BINDS@
	};
	constexpr int N=sizeof(aSettings)/sizeof(aSettings[0]);
	constexpr int B=sizeof(aBinds)/sizeof(aBinds[0]);
	static const char *const aPages[]={"Avoid","Expert","Defense","Precision","Hook","Combat","Dummy AI","Team","HOLD","Guide","Binds","System","Squad"};
	static const char *const aPagesRu[]={"Avoid","Эксперт","Защита","Точность","Крюк","Бой","Боты","Команда","HOLD","Справочник","Бинды","Система","Отряд"};
	static const char *const aIcons[]={FontIcon::HOUSE,FontIcon::ARROWS_LEFT_RIGHT,FontIcon::HEART,FontIcon::BORDER_ALL,FontIcon::ARROWS_ROTATE,FontIcon::CIRCLE_PLAY,FontIcon::USER,FontIcon::HEART,FontIcon::ARROWS_UP_DOWN,FontIcon::INFO,FontIcon::KEYBOARD,FontIcon::GEAR,FontIcon::LAYER_GROUP};
	static const char *const aModes[]={"Soft","Normal","Strong","Adaptive","Custom"};
	static const char *const aDummy[]={"Off","Aggressive","Guardian","Hybrid"};
	static const char *const aMain[]={"Off","Aggressive","Hybrid"};
	static const char *const aPower[]={"Normal","Strong","Extreme"};
	static const char *const aAccents[]={"Violet","Blue","Mint","Ember"};
	static const ColorRGBA aAccent[]={ColorRGBA(0.510f,0.349f,0.863f,1),ColorRGBA(0.20f,0.55f,0.92f,1),ColorRGBA(0.08f,0.68f,0.46f,1),ColorRGBA(0.88f,0.36f,0.22f,1)};
	static CScrollRegion s_Nav,s_aScroll[13];
	struct RowState { int m_Main=0,m_Info=0,m_Reset=0,m_Star=0,m_Value=0,m_Go=0; float m_Anim=-1.f; };
	static RowState s_aRows[N];
	static int s_aNav[13],s_aBindSelect[B],s_aBindCopy[B];
	static int s_Guide=-1,s_Jump=-1,s_Bind=-1,s_LastPage=-1,s_ResetConfirm=0,s_ProfileConfirm=0,s_TouchRemove=0;
	static bool s_FavoritesOnly=false,s_AdvancedBinds=false,s_SquadTuning=false,s_SquadAllies=false,s_AdvancedGuide=false;
	static int s_SquadSlot=0,s_DisconnectConfirm=-1;
	static int s_aSquadEdit[4]{},s_aSquadPlay[4]{},s_aSquadMode[4][4]{};
	static char s_aSearch[128]{},s_aNotice[256]{},s_aTouchLabel[64]{};
	static CLineInput s_Search(s_aSearch,sizeof(s_aSearch)),s_Label(s_aTouchLabel,sizeof(s_aTouchLabel));
	static CLineInput s_Whitelist(g_Config.m_ClAvoidDummyWhitelist,sizeof(g_Config.m_ClAvoidDummyWhitelist));
	static int s_X=60,s_Y=35,s_W=13,s_H=10,s_Style=0,s_Opacity=80;
	static bool s_ResetScroll=false;
	static CButtonContainer s_KeyReader,s_KeyClear;
	static CBindSlot s_Pending=EMPTY_BIND_SLOT,s_Old=EMPTY_BIND_SLOT;
	static std::string s_Conflict;
	static int s_aId[128]{};
	const bool Ru=g_Config.m_ClObsidianRussian!=0;
	auto Tr=[&](const char *pEn,const char *pRu){return Ru?pRu:pEn;};
	const auto Accent=aAccent[std::clamp(g_Config.m_ClObsidianAccent,0,3)];
	const ColorRGBA Panel(0.109f,0.113f,0.16f,0.97f),Muted(0.67f,0.69f,0.77f,1),White(0.95f,0.95f,0.99f,1);
	const float RowH=g_Config.m_ClObsidianCompact?32.f:39.f;
	const float Frame=std::clamp(Client()->FrameTimeAverage(),0.f,0.1f);
	auto Label=[&](const CUIRect &R,const char *pText,float Size,int Align,const ColorRGBA &Color)
	{
		SLabelProperties Props;
		Props.SetColor(Color);
		Props.m_MaxWidth=std::max(1.f,R.w-2.f);
		Props.m_StopAtEnd=true;
		Props.m_EllipsisAtEnd=true;
		Ui()->DoLabel(&R,pText,Size,Align,Props);
	};
	auto Button=[&](const void *pId,CUIRect R,const char *pText,bool Active=false)
	{
		if(R.w<5 || R.h<5)return false;
		const int Click=Ui()->DoButtonLogic(pId,Active,&R,BUTTONFLAG_LEFT);
		ColorRGBA C=Active?Accent:ColorRGBA(0.19f,0.20f,0.27f,1);
		C.a=Ui()->ButtonColorMul(pId);
		R.Draw(C,IGraphics::CORNER_ALL,5.f);
		R.Margin(3.f,&R);
		Label(R,pText,12.f,TEXTALIGN_MC,White);
		return Click!=0;
	};
	auto IconLabel=[&](const CUIRect &R,const char *pIcon,const ColorRGBA &Color)
	{
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Label(R,pIcon,13.f,TEXTALIGN_MC,Color);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	};
	auto Notice=[&](const char *pText){str_copy(s_aNotice,pText,sizeof(s_aNotice));};
	auto FavoriteKey=[&](int i){return str_startswith(aSettings[i].m_Command,"cl_legion_")?aSettings[i].m_Command:aSettings[i].m_Command[8]?aSettings[i].m_Command+9:"master";};
	auto IsFavorite=[&](int i)
	{
		const std::string Full=std::string(",")+g_Config.m_ClObsidianFavorites+",";
		return Full.find(std::string(",")+FavoriteKey(i)+",")!=std::string::npos;
	};
	auto ToggleFavorite=[&](int i)
	{
		std::string Full=std::string(",")+g_Config.m_ClObsidianFavorites+",";
		const std::string Token=std::string(",")+FavoriteKey(i)+",";
		const size_t At=Full.find(Token);
		std::string Out;
		if(At!=std::string::npos){Full.erase(At,Token.size()-1);Out=Full.size()>2?Full.substr(1,Full.size()-2):"";}
		else{Out=g_Config.m_ClObsidianFavorites;if(!Out.empty())Out+=',';Out+=FavoriteKey(i);}
		if(Out.size()<sizeof(g_Config.m_ClObsidianFavorites))str_copy(g_Config.m_ClObsidianFavorites,Out.c_str(),sizeof(g_Config.m_ClObsidianFavorites));
		else Notice(Tr("Favorite list is full","Список избранного заполнен"));
	};
	auto ChangePage=[&](int Page)
	{
		g_Config.m_ClObsidianPage=Page;
		s_Pending=EMPTY_BIND_SLOT;s_Conflict.clear();
		s_ResetConfirm=s_ProfileConfirm=s_TouchRemove=0;
		s_DisconnectConfirm=-1;s_DisconnectConfirm=-1;
		GameClient()->m_KeyBinder.AbortPendingKey();
	};
	auto FindSetting=[&](const int *pValue)
	{
		for(int i=0;i<N;++i)if(aSettings[i].m_pValue==pValue)return i;
		return -1;
	};
	auto Guide=[&](int i)
	{
		s_Guide=i;s_Jump=i;s_Search.Clear();ChangePage(9);
	};
	auto Matches=[&](const Setting &S)
	{
		return !s_aSearch[0] || str_utf8_find_nocase(S.m_Title,s_aSearch) || str_utf8_find_nocase(S.m_Command,s_aSearch) ||
			str_utf8_find_nocase(S.m_English,s_aSearch) || str_utf8_find_nocase(S.m_Russian,s_aSearch);
	};
	// Fixed schema, no console execution from imported text. Validate all keys,
	// ranges and duplicates before modifying any setting. Activation and ally
	// identity are deliberately excluded from reusable profiles.
	auto Encode=[&]()
	{
		std::string Out="OBSIDIAN1;";
		for(const auto &S:aSettings)if(S.m_Profile)
		{
			Out+=S.m_Command+9;Out+='=';Out+=std::to_string(*S.m_pValue);Out+=';';
		}
		return Out;
	};
	auto Decode=[&](const std::string &Text)
	{
		const std::string Prefix="OBSIDIAN1;";
		if(Text.size()>1950 || Text.compare(0,Prefix.size(),Prefix)!=0)return false;
		std::array<bool,N> Seen{};
		std::array<int,N> Values{};
		size_t Pos=Prefix.size();
		while(Pos<Text.size())
		{
			const size_t End=Text.find(';',Pos),Eq=Text.find('=',Pos);
			if(End==std::string::npos || Eq==std::string::npos || Eq>=End || Eq==Pos || Eq+1==End)return false;
			const std::string Key=Text.substr(Pos,Eq-Pos),Value=Text.substr(Eq+1,End-Eq-1);
			int i=0;
			while(i<N && (!aSettings[i].m_Profile || Key!=aSettings[i].m_Command+9))++i;
			if(i==N || !aSettings[i].m_Profile || Seen[i] || Value.size()>8)return false;
			for(char Ch:Value)if(Ch<'0'||Ch>'9')return false;
			const long V=std::strtol(Value.c_str(),nullptr,10);
			if(V<aSettings[i].m_Min || V>aSettings[i].m_Max)return false;
			Seen[i]=true;Values[i]=(int)V;Pos=End+1;
		}
		for(int i=0;i<N;++i)if(aSettings[i].m_Profile&&!Seen[i])return false;
		for(int i=0;i<N;++i)if(Seen[i])*aSettings[i].m_pValue=Values[i];
		return true;
	};

	MainView.Draw(ColorRGBA(0.063f,0.067f,0.098f,g_Config.m_ClObsidianOpacity/100.f),IGraphics::CORNER_ALL,10.f);
	MainView.Margin(10.f,&MainView);
	CUIRect Header,Nav,Content,Footer;
	MainView.HSplitTop(45.f,&Header,&MainView);
	MainView.HSplitTop(5.f,nullptr,&MainView);
	MainView.HSplitBottom(22.f,&MainView,&Footer);
	MainView.VSplitLeft(std::clamp(MainView.w*0.23f,86.f,155.f),&Nav,&Content);
	Content.VSplitLeft(9.f,nullptr,&Content);
	CUIRect Brand,Search,Status;
	Header.VSplitLeft(std::clamp(Header.w*0.34f,130.f,250.f),&Brand,&Search);
	Search.VSplitRight(83.f,&Search,&Status);
	CUIRect Title,Sub;
	Brand.HSplitTop(24.f,&Title,&Sub);
	Label(Title,"OBSIDIAN 2.0",20.f,TEXTALIGN_ML,White);
	Label(Sub,"BUILD @BUILD@   /   MINIMAL UI",10.f,TEXTALIGN_ML,Muted);
	Search.Margin(5.f,&Search);
	s_Search.SetEmptyText(Tr("Search settings / Guide / Binds","Поиск настроек, справки, биндов"));
	if(Ui()->DoEditBox_Search(&s_Search,&Search,12.f,false))
	{
		for(auto &Scroll:s_aScroll)Scroll.Reset();
		s_FavoritesOnly=false;
	}
	Status.Margin(6.f,&Status);
	if(Button(&s_aId[96],Status,g_Config.m_ClAvoid?"AVOID ON":"AVOID OFF",g_Config.m_ClAvoid!=0))g_Config.m_ClAvoid^=1;
	Nav.Draw(Panel,IGraphics::CORNER_ALL,7.f);
	Nav.Margin(5.f,&Nav);
	CScrollRegionParams Params;
	Params.m_ScrollbarThickness=13.f;Params.m_ScrollbarMargin=2.f;Params.m_ScrollUnit=80.f;
	Params.m_SliderColor=Accent;Params.m_SliderColorHover=Accent;Params.m_SliderColorGrabbed=Accent;
	s_Nav.Begin(&Nav,&Params);
	// Old saved page IDs are mapped without touching any gameplay setting.
	if(g_Config.m_ClObsidianPage>=2 && g_Config.m_ClObsidianPage<=4)g_Config.m_ClObsidianPage=1;
	if(g_Config.m_ClObsidianPage==6 || g_Config.m_ClObsidianPage==7)g_Config.m_ClObsidianPage=12;
	for(int i:{0,5,12,8,10,9,11})
	{
		CUIRect R={Nav.x,Nav.y,Nav.w,29.f};Nav.y+=33.f;
		if(!s_Nav.AddRect(R))continue;
		const bool Active=g_Config.m_ClObsidianPage==i || (i==11 && g_Config.m_ClObsidianPage==1);
		const int Click=Ui()->DoButtonLogic(&s_aNav[i],Active,&R,BUTTONFLAG_LEFT);
		if(Active)R.Draw(Accent,IGraphics::CORNER_ALL,5.f);
		else if(Ui()->HotItem()==&s_aNav[i])R.Draw(ColorRGBA(0.22f,0.23f,0.30f,1),IGraphics::CORNER_ALL,5.f);
		CUIRect Icon,Text;
		R.VSplitLeft(24.f,&Icon,&Text);
		IconLabel(Icon,aIcons[i],White);
		Label(Text,Ru?aPagesRu[i]:aPages[i],12.f,TEXTALIGN_ML,White);
		if(Click){ChangePage(i);s_Search.Clear();s_FavoritesOnly=false;}
	}
	s_Nav.End();

	const int Page=std::clamp(g_Config.m_ClObsidianPage,0,12);
	if(s_LastPage!=Page||s_ResetScroll)
	{
		s_ResetScroll=false;
		s_aScroll[Page].Reset();
		s_LastPage=Page;
	}
	CUIRect PageTitle;
	Content.HSplitTop(30.f,&PageTitle,&Content);
	Label(PageTitle,Ru?aPagesRu[Page]:aPages[Page],19.f,TEXTALIGN_ML,White);
	CScrollRegion &Scroll=s_aScroll[Page];
	Scroll.Begin(&Content,&Params);
	auto Row=[&](float Height,CUIRect &R,bool Reveal=false)
	{
		R={Content.x,Content.y,Content.w,Height};Content.y+=Height+5.f;
		return Scroll.AddRect(R,Reveal);
	};
	auto Line=[&](const char *pText,float Size=12.f,const ColorRGBA &C=ColorRGBA(0.67f,0.69f,0.77f,1))
	{
		CUIRect R;if(Row(Size+10.f,R))Label(R,pText,Size,TEXTALIGN_ML,C);
	};
	auto Heading=[&](const char *pText){Line(pText,15.f,White);};
	auto SingleButton=[&](int Id,const char *pText,bool Active=false)
	{
		CUIRect R;return Row(31.f,R)&&Button(&s_aId[Id],R,pText,Active);
	};
	auto Paint=[&](CUIRect R)
	{
		R.Draw(Panel,IGraphics::CORNER_ALL,7.f);
	};
	auto RenderSetting=[&](int i)
	{
		const auto &S=aSettings[i];auto &State=s_aRows[i];
		CUIRect R;
		const bool Reveal=s_Jump==i;
		if(!Row(RowH,R,Reveal)){if(Reveal)s_Jump=-1;return;}
		if(Reveal)s_Jump=-1;
		Paint(R);R.Margin(5.f,&R);
		CUIRect Info,Reset,Star,Control,Text;
		R.VSplitRight(21.f,&R,&Info);R.VSplitRight(22.f,&R,&Reset);R.VSplitRight(22.f,&R,&Star);
		R.VSplitRight(std::max(50.f,R.w*0.46f),&Text,&Control);
		Label(Text,S.m_Title,12.f,TEXTALIGN_ML,White);
		if(Button(&State.m_Info,Info,"i"))Guide(i);
		if(Button(&State.m_Reset,Reset,"R"))*S.m_pValue=S.m_Default;
		if(Button(&State.m_Star,Star,IsFavorite(i)?"*":"+",IsFavorite(i)))ToggleFavorite(i);
		if(S.m_Min==0&&S.m_Max==1)
		{
			Control.VSplitRight(std::min(51.f,Control.w),nullptr,&Control);
			Control.HMargin(3.f,&Control);
			const bool On=*S.m_pValue!=0;
			if(Ui()->DoButtonLogic(&State.m_Main,On,&Control,BUTTONFLAG_LEFT))*S.m_pValue=On?0:1;
			const float Goal=*S.m_pValue?1.f:0.f;
			if(State.m_Anim<0.f)State.m_Anim=Goal;
			State.m_Anim+=(Goal-State.m_Anim)*std::min(1.f,Frame*16.f);
			const float T=State.m_Anim;
			Control.Draw(ColorRGBA(0.22f+(Accent.r-0.22f)*T,0.23f+(Accent.g-0.23f)*T,0.29f+(Accent.b-0.29f)*T,1.f),IGraphics::CORNER_ALL,Control.h*0.5f);
			CUIRect Knob={Control.x+3.f+(Control.w-Control.h)*T,Control.y+3.f,Control.h-6.f,Control.h-6.f};
			Knob.Draw(White,IGraphics::CORNER_ALL,Knob.h*0.5f);
		}
		else if(S.m_pValue==&g_Config.m_ClAvoidMode||S.m_pValue==&g_Config.m_ClAvoidDummyMode||S.m_pValue==&g_Config.m_ClAvoidDummyPower||S.m_pValue==&g_Config.m_ClAvoidMainMode||str_startswith(S.m_Command,"cl_legion_mode_"))
		{
			const int V=std::clamp(*S.m_pValue,S.m_Min,S.m_Max);
			const char *pMode=S.m_pValue==&g_Config.m_ClAvoidMode?aModes[V]:(S.m_pValue==&g_Config.m_ClAvoidDummyMode||str_startswith(S.m_Command,"cl_legion_mode_"))?aDummy[V]:S.m_pValue==&g_Config.m_ClAvoidMainMode?aMain[V]:aPower[V];
			if(Button(&State.m_Main,Control,pMode,true))*S.m_pValue=(V+1)%(S.m_Max+1);
		}
		else
		{
			CUIRect Value,Slider;
			Control.VSplitRight(std::min(57.f,Control.w*0.48f),&Slider,&Value);
			Slider.Margin(4.f,&Slider);
			const float V=std::clamp((*S.m_pValue-S.m_Min)/(float)(S.m_Max-S.m_Min),0.f,1.f);
			const float New=Ui()->DoScrollbarH(&State.m_Main,&Slider,V,&Accent);
			if(New!=V)*S.m_pValue=std::clamp((int)(S.m_Min+New*(S.m_Max-S.m_Min)+0.5f),S.m_Min,S.m_Max);
			*S.m_pValue=(int)Ui()->DoValueSelector(&State.m_Value,&Value,"",*S.m_pValue,S.m_Min,S.m_Max);
		}
	};
	auto SettingWarning=[&]()
	{
		if(!g_Config.m_ClAvoidAutoJump&&g_Config.m_ClAvoidSmartDoubleJump)Line(Tr("Smart Double Jump needs Auto Jump.","Smart Double Jump требует Auto Jump."));
		if(!g_Config.m_ClAvoidAntiPull&&(g_Config.m_ClAvoidAntiDrag||g_Config.m_ClAvoidMultiPullDefense))Line(Tr("Drag / multi-pull defense needs Anti Pull.","Защита от затягивания требует Anti Pull."));
		if(!g_Config.m_ClAvoidAntiHammer&&g_Config.m_ClAvoidAntiCombo)Line(Tr("Anti Combo needs Anti Hammer.","Anti Combo требует Anti Hammer."));
	};
	if(Page==9)
	{
		Line(Tr("Search any function. Tap a card to expand.","Найдите функцию и откройте её карточку."));
		Line(Tr("Legion: select slots 0-3 in Squad or Binds. Off allows manual control of the selected slot.","Legion: выбор слота 0–3 в Squad или Binds. Off — ручное управление выбранным слотом."));
		Line(Tr("Extra connections require an authorized 0.6 server; extra manual controls have no native Avoid/HOLD assists.","Дополнительные подключения требуют разрешённый сервер 0.6; на ручных дополнительных слотах нет штатных Avoid/HOLD."));
		if(SingleButton(105,s_AdvancedGuide?Tr("Hide internal algorithms","Скрыть алгоритмы"):Tr("Show internal algorithms","Показать алгоритмы"),s_AdvancedGuide))s_AdvancedGuide=!s_AdvancedGuide;
		for(int Group:{0,5,12,8,11,1})
		{
			bool GroupHeading=false;
			for(int i=0;i<N;++i)
			{
				const auto &S=aSettings[i];if(S.m_Page!=Group||!Matches(S))continue;
				if(Group==1 && !s_AdvancedGuide && !s_aSearch[0] && s_Jump!=i && s_Guide!=i)continue;
				if(!GroupHeading){Heading(Ru?aPagesRu[Group]:aPages[Group]);GroupHeading=true;}
			CUIRect R,Text,Icon,Go;
			const bool Reveal=s_Jump==i;
			if(!Row(33.f,R,Reveal)){if(Reveal)s_Jump=-1;continue;}
			if(Reveal)s_Jump=-1;
			Paint(R);R.Margin(4.f,&R);
			R.VSplitRight(62.f,&Text,&Go);
			Text.VSplitLeft(22.f,&Icon,&Text);
			IconLabel(Icon,aIcons[S.m_Page],Accent);
			Label(Text,S.m_Title,13.f,TEXTALIGN_ML,White);
			if(Ui()->DoButtonLogic(&s_aRows[i].m_Info,s_Guide==i,&Text,BUTTONFLAG_LEFT))s_Guide=s_Guide==i?-1:i;
			if(Button(&s_aRows[i].m_Go,Go,Tr("Settings","Настр."))){s_Jump=i;s_FavoritesOnly=false;s_Search.Clear();ChangePage(S.m_Page); }
			if(s_Guide!=i)continue;
			Line(Ru?aPagesRu[S.m_Page]:aPages[S.m_Page],11.f,Accent);
			// Word-wrap without changing the engine's font or label state.
			const std::string Desc=Ru?S.m_Russian:S.m_English;
			std::string Current;
			size_t Pos=0;
			const size_t Limit=(size_t)std::max(22.f,Content.w/7.f);
			while(Pos<Desc.size())
			{
				size_t End=Desc.find(' ',Pos);if(End==std::string::npos)End=Desc.size();
				const std::string Word=Desc.substr(Pos,End-Pos);
				if(!Current.empty()&&Current.size()+Word.size()+1>Limit){Line(Current.c_str(),12.f,White);Current.clear();}
				if(!Current.empty())Current+=' ';
				Current+=Word;Pos=End+1;
			}
			if(!Current.empty())Line(Current.c_str(),12.f,White);
			char aDetails[160];
			str_format(aDetails,sizeof(aDetails),"%s %d   |   %s %d - %d",Tr("Default:","По умолчанию:"),S.m_Default,Tr("Range:","Диапазон:"),S.m_Min,S.m_Max);
			Line(aDetails);
			Line(S.m_Command,11.f,Accent);
			Line(Tr("Start with the default. Server physics and CPU limits still apply.","Начните со значения по умолчанию. Действуют физика сервера и лимиты CPU."),10.f);
			if(S.m_Page==0||S.m_Page==1||S.m_Page==2||S.m_Page==4||S.m_Page==6||S.m_Page==8)
				Line(Tr("More search or deeper prediction may increase CPU time.","Расширение поиска или прогноза может повысить нагрузку."),10.f);
		}
		}
		Heading(Tr("Shared whitelist","Общий список союзников"));
		Line(Tr("Exact comma-separated names; session only. Owner is always allied.","Имена через запятую, точное совпадение; только сессия. Владелец — союзник."));
		Line("cl_avoid_dummy_whitelist",11.f,Accent);
		if(SingleButton(30,Tr("Open squad whitelist","Открыть список союзников"))){s_SquadAllies=true;s_Search.Clear();ChangePage(12);}
	}
	else if(Page==10)
	{
		auto &Binds=GameClient()->m_Binds;
		auto &Touch=GameClient()->m_TouchControls;
		Line(Tr("Choose a command to assign a key or create a touch button.","Выберите команду, чтобы назначить клавишу или сенсорную кнопку."));
		if(SingleButton(97,s_AdvancedBinds?Tr("Hide internal algorithm binds","Скрыть бинды алгоритмов"):Tr("Show internal algorithm binds","Показать бинды алгоритмов"),s_AdvancedBinds))s_AdvancedBinds=!s_AdvancedBinds;
		if(s_Bind>=0&&s_Bind<B)
		{
			const auto &Item=aBinds[s_Bind];
			Heading(Item.m_Title);Line(Item.m_Command,11.f,Accent);
			const int Index=FindSetting(Item.m_pValue);
			if(Index>=0)Line(Ru?aSettings[Index].m_Russian:aSettings[Index].m_English);
			CBindSlot Current=EMPTY_BIND_SLOT;
			for(int Mask=0;Mask<KeyModifier::COMBINATION_COUNT&&Current==EMPTY_BIND_SLOT;++Mask)
				for(int Key=KEY_FIRST+1;Key<KEY_LAST;++Key)
					if(str_comp(Binds.Get(Key,Mask),Item.m_Command)==0){Current=CBindSlot(Key,Mask);break;}
			CUIRect R,Left,Right;
			if(Row(33.f,R))
			{
				R.VSplitMid(&Left,&Right,5.f);
				Label(Left,Tr("Bind / change / remove key","Назначить / изменить / удалить"),12.f,TEXTALIGN_ML,White);
				const auto Result=GameClient()->m_KeyBinder.DoKeyReader(&s_KeyReader,&s_KeyClear,&Right,Current,false);
				if(!Result.m_Aborted&&Result.m_Bind!=Current)
				{
					const auto New=Result.m_Bind;
					const char *pExisting=New==EMPTY_BIND_SLOT?"":Binds.Get(New);
					if(pExisting[0]&&str_comp(pExisting,Item.m_Command)!=0)
					{
						s_Pending=New;s_Old=Current;s_Conflict=pExisting;
					}
					else
					{
						if(Current!=EMPTY_BIND_SLOT)Binds.Bind(Current.m_Key,"",false,Current.m_ModifierMask);
						if(New!=EMPTY_BIND_SLOT)Binds.Bind(New.m_Key,Item.m_Command,false,New.m_ModifierMask);
						Notice(Tr("Keyboard binding updated","Бинд изменён"));
					}
				}
			}
			if(s_Pending!=EMPTY_BIND_SLOT)
			{
				Line(Tr("Key conflict. Existing command:","Конфликт клавиши. Существующая команда:"),13.f,Accent);
				Line(s_Conflict.c_str());
				if(Row(30.f,R))
				{
					R.VSplitMid(&Left,&Right,5.f);
					if(Button(&s_aId[2],Left,Tr("Replace","Заменить"),true))
					{
						// Recheck the conflict at confirmation, not only when selected.
						if(s_Conflict==Binds.Get(s_Pending))
						{
							if(s_Old!=EMPTY_BIND_SLOT&&str_comp(Binds.Get(s_Old),Item.m_Command)==0)Binds.Bind(s_Old.m_Key,"",false,s_Old.m_ModifierMask);
							Binds.Bind(s_Pending.m_Key,Item.m_Command,false,s_Pending.m_ModifierMask);
							Notice(Tr("Binding replaced","Бинд заменён"));
						}
						else Notice(Tr("Binding changed; select it again","Бинд изменился; выберите снова"));
						s_Pending=EMPTY_BIND_SLOT;s_Conflict.clear();
					}
					if(Button(&s_aId[3],Right,Tr("Cancel","Отмена"))){s_Pending=EMPTY_BIND_SLOT;s_Conflict.clear();}
				}
			}
			Heading(Tr("Touch button","Сенсорная кнопка"));
			char aCount[64];str_format(aCount,sizeof(aCount),"%s %d",Tr("Matching buttons:","Совпадающих кнопок:"),Touch.ObsidianTouchCount(Item.m_Command));Line(aCount);
			if(Row(32.f,R))Ui()->DoEditBox(&s_Label,&R,13.f);
			auto TouchValue=[&](int Id,const char *pLabel,int &V,int Min,int Max){if(Row(30.f,R))Ui()->DoScrollbarOption(&s_aId[Id],&V,&R,pLabel,Min,Max);};
			TouchValue(4,"X %",s_X,0,95);TouchValue(5,"Y %",s_Y,0,95);
			TouchValue(6,Tr("Width %","Ширина %"),s_W,5,50);TouchValue(7,Tr("Height %","Высота %"),s_H,5,50);
			TouchValue(8,Tr("Button opacity %","Прозрачность кнопки %"),s_Opacity,10,100);
			char aStyle[80];str_format(aStyle,sizeof(aStyle),"%s: %s",Tr("Button color","Цвет кнопки"),aAccents[std::clamp(s_Style,0,3)]);
			if(SingleButton(31,aStyle,true))s_Style=(s_Style+1)%4;
			if(SingleButton(9,Touch.ObsidianTouchCount(Item.m_Command)?Tr("Save first matching button","Сохранить первую кнопку"):Tr("Add Touch Button","Добавить кнопку"),true))
			{
				const CTouchControls::CUnitRect Rect={s_X*10000,s_Y*10000,s_W*10000,s_H*10000};
				const bool Ok=Touch.ObsidianTouchChange(Item.m_Command,s_aTouchLabel[0]?s_aTouchLabel:Item.m_Title,Rect,s_Style,s_Opacity,false);
				Notice(Ok?Tr("Touch layout saved","Раскладка сохранена"):Tr("Not saved: overlap, invalid layout, unsaved editor or file error","Не сохранено: пересечение, раскладка, редактор или ошибка файла"));
			}
			if(Touch.ObsidianTouchCount(Item.m_Command))
			{
				if(SingleButton(10,s_TouchRemove?Tr("Confirm remove first matching button","Подтвердить удаление первой кнопки"):Tr("Remove touch button","Удалить кнопку")))
				{
					if(s_TouchRemove){Notice(Touch.ObsidianTouchChange(Item.m_Command,"",{},0,80,true)?Tr("Removed","Удалено"):Tr("Not removed","Не удалено"));s_TouchRemove=0;}
					else s_TouchRemove=1;
				}
				if(s_TouchRemove&&SingleButton(11,Tr("Cancel removal","Отмена удаления")))s_TouchRemove=0;
			}
			if(SingleButton(12,Tr("Close command editor","Закрыть редактор команды"))){s_Bind=-1;s_Pending=EMPTY_BIND_SLOT;GameClient()->m_KeyBinder.AbortPendingKey();}
		}
		for(int i=0;i<B;++i)
		{
			const auto &Item=aBinds[i];
			const int Index=FindSetting(Item.m_pValue);
			if(!s_aSearch[0]&&!s_AdvancedBinds&&Index>=0&&aSettings[Index].m_Page==1&&s_Bind!=i)continue;
			if(s_aSearch[0]&&!str_utf8_find_nocase(Item.m_Title,s_aSearch)&&!str_utf8_find_nocase(Item.m_Command,s_aSearch)&&(Index<0||!Matches(aSettings[Index])))continue;
			CUIRect R,Text,Copy,Edit,Top,Bottom;
			if(!Row(57.f,R))continue;
			Paint(R);R.Margin(4.f,&R);
			R.VSplitRight(53.f,&R,&Copy);R.VSplitRight(63.f,&Text,&Edit);
			Text.HSplitTop(22.f,&Top,&Bottom);
			char aName[180],aKey[64]{};
			Binds.GetKey(Item.m_Command,aKey,sizeof(aKey));
			const bool On=Item.m_On==-3?false:Item.m_On==-2?(g_Config.m_ClAvoidMainMode||g_Config.m_ClAvoidDummyMode||g_Config.m_ClLegionMode2||g_Config.m_ClLegionMode3):Item.m_On<0?*Item.m_pValue!=0:*Item.m_pValue==Item.m_On;
			str_format(aName,sizeof(aName),"%s  [%s]  %s",Item.m_Title,Item.m_On==-3?"CMD":On?"ON":"OFF",aKey[0]?aKey:"--");
			Label(Top,aName,12.f,TEXTALIGN_ML,On?Accent:White);
			Label(Bottom,Item.m_Command,10.f,TEXTALIGN_ML,Muted);
			if(Button(&s_aBindCopy[i],Copy,Tr("Copy","Копия"))){Input()->SetClipboardText(Item.m_Command);Notice(Tr("Copied","Скопировано"));}
			if(Button(&s_aBindSelect[i],Edit,Tr("Manage","Настр."),s_Bind==i))
			{
				GameClient()->m_KeyBinder.AbortPendingKey();s_Bind=i;s_Pending=EMPTY_BIND_SLOT;s_Conflict.clear();s_TouchRemove=0;
				s_Label.Set(Item.m_Title);s_X=60;s_Y=35;s_W=13;s_H=10;
				s_Style=g_Config.m_ClObsidianAccent;s_Opacity=g_Config.m_ClObsidianTouchOpacity;
				CTouchControls::CUnitRect Rect{};char aLabel[64]{};
				int Style=-1,Opacity=80;
				if(Touch.ObsidianTouchRead(Item.m_Command,aLabel,sizeof(aLabel),Rect,Style,Opacity))
				{
					s_Label.Set(aLabel);s_X=Rect.m_X/10000;s_Y=Rect.m_Y/10000;s_W=Rect.m_W/10000;s_H=Rect.m_H/10000;
					if(Style>=0){s_Style=Style;s_Opacity=Opacity;}
				}
				s_ResetScroll=true;
			}
		}
	}
	else
	{
		if(Page==0&&!s_aSearch[0])
		{
			Line(Tr("Core protection algorithms work together. Individual switches remain in Expert.","Алгоритмы защиты работают вместе. Отдельные переключатели — в разделе Эксперт."));
			Line(GameClient()->m_Controls.m_Avoid.Status(),11.f,White);
			if(SingleButton(13,s_FavoritesOnly?Tr("Show Avoid settings","Все настройки Avoid"):Tr("Favorites","Избранное"),s_FavoritesOnly))s_FavoritesOnly=!s_FavoritesOnly;
			SettingWarning();
		}
		if(Page==1&&!s_aSearch[0])
		{
			if(SingleButton(106,Tr("Back to System","Назад в систему")))ChangePage(11);
			Line(Tr("Advanced controls for diagnostics. Defaults are recommended.","Расширенные настройки для диагностики. Рекомендуются значения по умолчанию."));
			if(SingleButton(98,Tr("Restore internal algorithm defaults","Восстановить настройки алгоритмов")))
			{
				for(const auto &S:aSettings)if(S.m_Page==1)*S.m_pValue=S.m_Default;
				Notice(Tr("Internal defaults restored","Настройки алгоритмов восстановлены"));
			}
			SettingWarning();
		}
		if(Page==12&&!s_aSearch[0])
		{
			int *apRescue[]={&g_Config.m_ClLegionRescue0,&g_Config.m_ClLegionRescue1,&g_Config.m_ClLegionRescue2,&g_Config.m_ClLegionRescue3};
			int *apMode[]={&g_Config.m_ClAvoidMainMode,&g_Config.m_ClAvoidDummyMode,&g_Config.m_ClLegionMode2,&g_Config.m_ClLegionMode3};
			int *apFollow[]={nullptr,&g_Config.m_ClAvoidFollowMain,&g_Config.m_ClLegionFollow2,&g_Config.m_ClLegionFollow3};
			int *apDistance[]={nullptr,&g_Config.m_ClAvoidDummyFollow,&g_Config.m_ClLegionDistance2,&g_Config.m_ClLegionDistance3};
			auto DrawOption=[&](int *p){if(p){const int i=FindSetting(p);if(i>=0)RenderSetting(i);}};
			// Guide jumps open the correct slot or the shared panel without changing play control.
			if(s_Jump>=0 && s_Jump<N && aSettings[s_Jump].m_Page==12)
			{
				const auto *p=aSettings[s_Jump].m_pValue;
				int Slot=-1;
				for(int j=0;j<4;++j)if(p==apMode[j] || p==apRescue[j] || p==apFollow[j] || p==apDistance[j])Slot=j;
				if(Slot>=0)s_SquadSlot=Slot;
				else s_SquadTuning=true;
			}
			const bool Online=Client()->State()==IClient::STATE_ONLINE;
			const int Selected=GameClient()->m_LegionView>=2?GameClient()->m_LegionView:g_Config.m_ClDummy;
			bool aOpen[4]{},aReady[4]{};
			int aLocal[4]{};
			int Connected=0,Active=0,Free=-1;
			for(int s=0;s<4;++s)
			{
				aOpen[s]=s==0?Online:s==1?Client()->DummyConnected()||Client()->DummyConnecting():Client()->LegionOpen(s);
				aLocal[s]=s<2?GameClient()->m_aLocalIds[s]:Client()->LegionId(s);
				aReady[s]=Online && aOpen[s] && aLocal[s]>=0 && aLocal[s]<MAX_CLIENTS && (s!=1 || Client()->DummyConnected());
				Connected+=aReady[s];Active+=aReady[s] && *apMode[s]!=0;
				if(s>0 && !aOpen[s] && Free<0 && (s==1 || !Client()->IsSixup()))Free=s;
			}
			auto Connect=[&](int s)
			{
				if(!Online || !Client()->DummyAllowed() || s<1 || s>=4 || aOpen[s] || (s>=2 && Client()->IsSixup()))return;
				if(s==1)Client()->DummyConnect();
				else{char aCmd[48];str_format(aCmd,sizeof(aCmd),"legion_connect %d",s);Console()->ExecuteLine(aCmd,IConsole::CLIENT_ID_UNSPECIFIED);}
				s_SquadSlot=s;s_DisconnectConfirm=-1;
				Notice(Tr("Connection requested; check slot status","Подключение запрошено; проверьте статус слота"));
			};
			char aSummary[100];str_format(aSummary,sizeof(aSummary),"%s %d/4   |   AI %d",Tr("Connected","Подключено"),Connected,Active);
			Heading(aSummary);
			CUIRect R,L,Right;
			if(Row(34.f,R))
			{
				R.VSplitMid(&L,&Right,5.f);
				if(Button(&s_aId[35],L,Tr("STOP ALL AI","СТОП ВСЕ ИИ"),Active>0))GameClient()->LegionStop();
				if(Online && Free>=1 && Client()->DummyAllowed())
				{
					if(Button(&s_aId[36],Right,Tr("+ Add dummy","+ Добавить dummy")))Connect(Free);
				}
				else Label(Right,Tr("No available slot","Нет доступного слота"),11.f,TEXTALIGN_MC,Muted);
			}
			Line(Tr("Tap a row to edit. Select switches character; Off enables manual input.","Строка — настройки. Выбор — персонаж; Off — ручное управление."),11.f);
			for(int s=0;s<4;++s)
			{
				if(!Row(39.f,R))continue;
				Paint(R);R.Margin(3.f,&R);
				CUIRect Edit,Play,Top,Bottom;
				R.VSplitRight(std::min(69.f,R.w*0.30f),&Edit,&Play);
				Edit.HSplitTop(17.f,&Top,&Bottom);
				const int Id=aLocal[s];
				char aName[128],aState[128];
				const char *pName=aReady[s] && GameClient()->m_aClients[Id].m_Active?GameClient()->m_aClients[Id].m_aName:"";
				str_format(aName,sizeof(aName),"%s %d%s%s%s",s?"Dummy":"Main",s,pName[0]?" / ":"",pName,aReady[s]&&Selected==s?" *":"");
				const char *pMode=s?aDummy[std::clamp(*apMode[s],0,3)]:aMain[std::clamp(*apMode[s],0,2)];
				str_format(aState,sizeof(aState),"%s | %s",aReady[s]?Tr("Online","В сети"):aOpen[s]?Tr("Connecting","Подключение"):Tr("Offline","Не в сети"),pMode);
				if(s_SquadSlot==s)Edit.Draw(ColorRGBA(Accent.r,Accent.g,Accent.b,0.30f),IGraphics::CORNER_ALL,5.f);
				Label(Top,aName,12.f,TEXTALIGN_ML,White);Label(Bottom,aState,10.f,TEXTALIGN_ML,Muted);
				if(Ui()->DoButtonLogic(&s_aSquadEdit[s],s_SquadSlot==s,&Edit,BUTTONFLAG_LEFT)){s_SquadSlot=s;s_DisconnectConfirm=-1;}
				if(aReady[s])
				{
					if(Button(&s_aSquadPlay[s],Play,Selected==s?Tr("Active","Активен"):Tr("Select","Выбрать"),Selected==s))
					{
						if(Selected==s || GameClient()->LegionSelect(s)){s_SquadSlot=s;s_DisconnectConfirm=-1;}
						else Notice(Tr("Character unavailable","Персонаж недоступен"));
					}
				}
				else Label(Play,"--",12.f,TEXTALIGN_MC,Muted);
			}
			const int s=std::clamp(s_SquadSlot,0,3),Id=aLocal[s];
			char aLabel[192],aStatus[192];
			str_format(aLabel,sizeof(aLabel),"%s %d / %s",s?"Dummy":"Main",s,Tr("Settings","Настройки"));
			Heading(aLabel);
			if(aReady[s] && GameClient()->m_aClients[Id].m_Active)
			{
				const auto &Tee=GameClient()->m_aClients[Id];
				str_format(aLabel,sizeof(aLabel),"#%d  %s  |  skin: %s",Id,Tee.m_aName,Tee.m_aSkinName);Line(aLabel,12.f,White);
				const auto *pChar=GameClient()->m_PredictedWorld.GetCharacterById(Id);
				const auto &AI=s==0?GameClient()->m_MainAI:s==1?GameClient()->m_DummyAI:GameClient()->m_aExtraAI[s-2];
				const char *pFreeze=!pChar?"No character":pChar->Core()->m_DeepFrozen?"Deep freeze":pChar->Core()->m_LiveFrozen?"Live freeze":pChar->m_FreezeTime>0?"Frozen":"Unfrozen";
				str_format(aStatus,sizeof(aStatus),"%s | %s | AI %.2f ms",pFreeze,*apMode[s]?AI.Status():Tr("Off","Выкл"),*apMode[s]?GameClient()->m_aLegionCpuUs[s]/1000.f:0.f);
				Line(aStatus,11.f);
			}
			// Direct selection; use two columns on narrow screens so names remain readable.
			Heading(Tr("AI mode","Режим ИИ"));
			const int Count=s?4:3;
			const int Columns=Content.w<360.f?2:Count;
			const int ModeIndex=FindSetting(apMode[s]);
			const bool Reveal=ModeIndex>=0 && s_Jump==ModeIndex;
			for(int k=0;k<Count;k+=Columns)
			{
				if(!Row(34.f,R,Reveal && k==0))continue;
				const float W=R.w/Columns;
				for(int v=k;v<std::min(k+Columns,Count);++v)
				{
					CUIRect Cell={R.x+(v-k)*W,R.y,W-3.f,R.h};
					const char *pMode=v==0?Tr("Off / Manual","Выкл / Ручной"):s?aDummy[v]:aMain[v];
					if(Button(&s_aSquadMode[s][v],Cell,pMode,*apMode[s]==v))
					{
						if(aReady[s] || v==0)*apMode[s]=v;
						else Notice(Tr("Connect this slot first","Сначала подключите слот"));
					}
				}
			}
			if(Reveal)s_Jump=-1;
			DrawOption(apRescue[s]);DrawOption(apFollow[s]);DrawOption(apDistance[s]);
			if(s>0 && Online)
			{
				if(!aOpen[s] && Client()->DummyAllowed() && (s==1 || !Client()->IsSixup()))
				{
					if(SingleButton(99,Tr("Connect this dummy","Подключить этого dummy")))Connect(s);
				}
				else if(aOpen[s] && (s>=2 || Client()->DummyConnected()))
				{
					if(SingleButton(100,s_DisconnectConfirm==s?Tr("Confirm disconnect","Подтвердить отключение"):Tr("Disconnect / cancel connection","Отключить / отменить подключение")))
					{
						if(s_DisconnectConfirm==s)
						{
							if(s==1)Client()->DummyDisconnect(nullptr);
							else{char aCmd[48];str_format(aCmd,sizeof(aCmd),"legion_disconnect %d",s);Console()->ExecuteLine(aCmd,IConsole::CLIENT_ID_UNSPECIFIED);}
							s_DisconnectConfirm=-1;
						}
						else s_DisconnectConfirm=s;
					}
					if(s_DisconnectConfirm==s && SingleButton(101,Tr("Cancel","Отмена")))s_DisconnectConfirm=-1;
				}
			}
			if(SingleButton(102,s_SquadTuning?Tr("Hide shared tuning","Скрыть общие настройки"):Tr("Shared AI tuning","Общие настройки ИИ"),s_SquadTuning))s_SquadTuning=!s_SquadTuning;
			if(s_SquadTuning)
			{
				Line("Aggressive");
				DrawOption(&g_Config.m_ClAvoidMultiThreat);
				for(int *p:{&g_Config.m_ClAvoidDummyPower,&g_Config.m_ClAvoidDummyAggression,&g_Config.m_ClAvoidDummyRange,&g_Config.m_ClAvoidDummyHorizon,&g_Config.m_ClAvoidDummyCombatHorizon,&g_Config.m_ClAvoidDummyBudget,&g_Config.m_ClAvoidDummyAutoRescue,&g_Config.m_ClAvoidDummyPredictRescue})DrawOption(p);
				Line(GameClient()->m_Controls.m_AiBudget.Line());
			}
			if(SingleButton(103,s_SquadAllies?Tr("Hide whitelist","Скрыть союзников"):Tr("Shared whitelist","Общий список союзников"),s_SquadAllies))s_SquadAllies=!s_SquadAllies;
			if(s_SquadAllies)
			{
				Line(Tr("Exact names, comma-separated; session only.","Точные имена через запятую; только сессия."));
				if(Row(32.f,R))Ui()->DoEditBox(&s_Whitelist,&R,13.f);
			}
			Line(Tr("Extra slots require an authorized 0.6 server.","Дополнительные слоты требуют разрешённый сервер 0.6."),10.f);
		}
		bool Found=false;
		for(int Section=0;Section<2;++Section)
		{
			bool HeaderDrawn=false;
			for(int i=0;i<N;++i)
			{
				const auto &S=aSettings[i];
				if(!Matches(S))continue;
				const bool Mode=S.m_pValue==&g_Config.m_ClAvoidMode||S.m_pValue==&g_Config.m_ClAvoidDummyMode||S.m_pValue==&g_Config.m_ClAvoidDummyPower||S.m_pValue==&g_Config.m_ClAvoidMainMode||str_startswith(S.m_Command,"cl_legion_mode_");
				if((S.m_Max>1&&!Mode?1:0)!=Section)continue;
				if(s_aSearch[0]||(Page==0&&s_FavoritesOnly?IsFavorite(i):Page!=12&&S.m_Page==Page))
				{
					if(!HeaderDrawn){Heading(Section?Tr("Fine tuning","Точная настройка"):Tr("Core controls","Основные функции"));HeaderDrawn=true;}
					RenderSetting(i);Found=true;
				}
			}
		}
		if(!Found && (Page!=12 || s_aSearch[0]))Line(Tr("No matching settings","Нет подходящих настроек"));
		if(Page==11&&!s_aSearch[0])
		{
			Heading(Tr("Performance","Производительность"));
			char aPerf[120];str_format(aPerf,sizeof(aPerf),"%.0f FPS",1.f/std::max(Frame,0.001f));Line(aPerf);
			Line(GameClient()->m_Controls.m_AiBudget.Line());
			Line(GameClient()->m_Controls.m_Avoid.Performance());
			if(SingleButton(104,Tr("Expert settings","Расширенные настройки")))ChangePage(1);
			Heading(Tr("Interface","Интерфейс"));
			char aAccentName[64];str_format(aAccentName,sizeof(aAccentName),"%s: %s",Tr("Accent","Цвет"),aAccents[std::clamp(g_Config.m_ClObsidianAccent,0,3)]);
			if(SingleButton(14,aAccentName,true))g_Config.m_ClObsidianAccent=(g_Config.m_ClObsidianAccent+1)%4;
			if(SingleButton(15,g_Config.m_ClObsidianRussian?"Language: Русский":"Language: English"))g_Config.m_ClObsidianRussian^=1;
			if(SingleButton(16,g_Config.m_ClObsidianCompact?Tr("Compact: ON","Компактный: ON"):Tr("Compact: OFF","Компактный: OFF"),g_Config.m_ClObsidianCompact))g_Config.m_ClObsidianCompact^=1;
			CUIRect R;
			if(Row(30.f,R))Ui()->DoScrollbarOption(&s_aId[17],&g_Config.m_ClObsidianOpacity,&R,Tr("Menu opacity %","Прозрачность меню %"),65,100);
			if(Row(30.f,R))Ui()->DoScrollbarOption(&s_aId[18],&g_Config.m_ClObsidianHudScale,&R,Tr("HUD text size %","Размер HUD %"),75,150);
			if(Row(30.f,R))Ui()->DoScrollbarOption(&s_aId[19],&g_Config.m_ClObsidianTouchOpacity,&R,Tr("Touch opacity %","Прозрачность кнопок %"),10,100);
			Heading(Tr("Profiles / clipboard","Профили / буфер"));
			Line(Tr("Profiles exclude active modes, whitelist and key bindings.","Профили не включают активные режимы, список союзников и бинды."));
			if(SingleButton(107,s_ProfileConfirm==4?Tr("Confirm built-in profile","Подтвердить загрузку"):Tr("Load built-in profile","Загрузить встроенный профиль")))
			{
				if(s_ProfileConfirm==4)
				{
					Notice(Decode(@STARTUP_PROFILE@)?Tr("Profile loaded","Профиль загружен"):Tr("Invalid profile","Неверный профиль"));
					s_ProfileConfirm=0;
				}
				else s_ProfileConfirm=4;
			}
			if(SingleButton(20,Tr("Export settings to clipboard","Экспорт настроек в буфер"))){const auto Text=Encode();Input()->SetClipboardText(Text.c_str());Notice(Tr("Exported","Экспортировано"));}
			if(SingleButton(21,s_ProfileConfirm==3?Tr("Confirm clipboard import","Подтвердить импорт"):Tr("Import settings from clipboard","Импорт настроек из буфера")))
			{
				if(s_ProfileConfirm==3){Notice(Decode(Input()->GetClipboardText())?Tr("Imported","Импортировано"):Tr("Invalid profile; no changes","Неверный профиль; без изменений"));s_ProfileConfirm=0;}else s_ProfileConfirm=3;
			}
			for(int Slot=0;Slot<2;++Slot)
			{
				char *pProfile=Slot?g_Config.m_ClObsidianProfile2:g_Config.m_ClObsidianProfile1;
				char aSave[80],aLoad[80];
				str_format(aSave,sizeof(aSave),"%s %d%s",Tr("Save profile","Сохранить профиль"),Slot+1,pProfile[0]?" (*)":"");
				str_format(aLoad,sizeof(aLoad),"%s %d",s_ProfileConfirm==Slot+1?Tr("Confirm load","Подтвердить загрузку"):Tr("Load profile","Загрузить профиль"),Slot+1);
				if(SingleButton(22+Slot*2,aSave)){const auto Text=Encode();str_copy(pProfile,Text.c_str(),sizeof(g_Config.m_ClObsidianProfile1));Notice(Tr("Profile saved","Профиль сохранён"));}
				if(pProfile[0]&&SingleButton(23+Slot*2,aLoad))
				{
					if(s_ProfileConfirm==Slot+1){Notice(Decode(pProfile)?Tr("Profile loaded","Профиль загружен"):Tr("Invalid profile; no changes","Неверный профиль; без изменений"));s_ProfileConfirm=0;}else s_ProfileConfirm=Slot+1;
				}
			}
			if(s_ProfileConfirm&&SingleButton(26,Tr("Cancel import / load","Отмена загрузки")))s_ProfileConfirm=0;
			Heading(Tr("Reset","Сброс"));
			if(SingleButton(27,s_ResetConfirm?Tr("Confirm reset all Avoid settings","Подтвердить сброс настроек Avoid"):Tr("Reset Avoid settings","Сброс настроек Avoid")))
			{
				if(s_ResetConfirm){for(const auto &S:aSettings)*S.m_pValue=S.m_Default;s_ResetConfirm=0;Notice(Tr("Defaults restored","Настройки восстановлены"));}else s_ResetConfirm=1;
			}
			if(s_ResetConfirm&&SingleButton(28,Tr("Cancel reset","Отмена сброса")))s_ResetConfirm=0;
			SettingWarning();
		}
	}
	Scroll.End();
	Label(Footer,s_aNotice[0]?s_aNotice:Tr("Native DDNet UI  /  permitted training only","Нативный DDNet UI  /  только разрешённые тренировки"),10.f,TEXTALIGN_ML,Muted);
}
