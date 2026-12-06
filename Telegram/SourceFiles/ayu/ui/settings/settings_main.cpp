// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_main.h"

#include "settings/sections/settings_main.h"
#include "lang_auto.h"
#include "ayu/ayu_settings.h"
#include "ayu/ui/ayu_logo.h"
#include "ayu/ui/settings/settings_appearance.h"
#include "ayu/ui/settings/settings_ayu.h"
#include "ayu/ui/settings/settings_chats.h"
#include "ayu/ui/settings/settings_filters.h"
#include "ayu/ui/settings/settings_general.h"
#include "ayu/ui/settings/settings_other.h"
#include "core/version.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "styles/style_ayu_settings.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "ui/painter.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>

namespace Settings {

using namespace Builder;

namespace {

void BuildLogo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto logo = object_ptr<Ui::RpWidget>(ctx.container);
		const auto logoRaw = logo.data();
		logoRaw->resize(
			QSize(st::settingsCloudPasswordIconSize,
				st::settingsCloudPasswordIconSize));
		logoRaw->setNaturalWidth(st::settingsCloudPasswordIconSize);
		logoRaw->paintRequest(
		) | rpl::on_next([=] {
			auto p = QPainter(logoRaw);
			const auto image = AyuAssets::currentAppLogoPad();
			if (!image.isNull()) {
				const auto size = st::settingsCloudPasswordIconSize;
				const auto scaled = image.scaled(
					size * style::DevicePixelRatio(),
					size * style::DevicePixelRatio(),
					Qt::KeepAspectRatio,
					Qt::SmoothTransformation);
				p.drawImage(QRect(0, 0, size, size), scaled);
			}
		}, logoRaw->lifetime());
		return { .widget = std::move(logo), .align = style::al_top };
	});
}

void BuildVersionInfo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				rpl::single(
					QString("WildGram Desktop v")
					+ QString::fromLatin1(AppVersionStr)),
				st::boxTitle),
			.align = style::al_top,
		};
	});

	builder.addSkip();

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				tr::ayu_SettingsDescription(),
				st::centeredBoxLabel),
			.align = style::al_top,
		};
	});
}

void BuildCategories(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSkip();
	builder.addSkip();
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	builder.addSubsectionTitle(tr::ayu_CategoriesHeader());

	builder.addSectionButton({
		.title = rpl::single(QString("WildGram")),
		.targetSection = AyuGhost::Id(),
		.icon = { &st::menuIconGroupReactions },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryFilters(),
		.targetSection = AyuFilters::Id(),
		.icon = { &st::menuIconTagFilter },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryGeneral(),
		.targetSection = AyuGeneral::Id(),
		.icon = { &st::menuIconShowAll },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryAppearance(),
		.targetSection = AyuAppearance::Id(),
		.icon = { &st::menuIconPalette },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryChats(),
		.targetSection = AyuChats::Id(),
		.icon = { &st::menuIconChatBubble },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryOther(),
		.targetSection = AyuOther::Id(),
		.icon = { &st::menuIconFave },
	});
	builder.addButton({
		.id = u"ayu/plugins"_q,
		.title = rpl::single(QString("Plugins")),
		.icon = { &st::menuIconCustomize },
		.onClick = [=] {
			const auto controller = builder.controller();
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(rpl::single(QString("WildGram Plugins")));
				const auto container = box->verticalLayout();
				const auto pluginsDir = cWorkingDir() + u"tdata/plugins"_q;
				QDir().mkpath(pluginsDir);

				const auto refresh = std::make_shared<Fn<void()>>();
				const auto listWrap = container->add(
					object_ptr<Ui::VerticalLayout>(container));

				*refresh = [=] {
					while (listWrap->count() > 0) {
						delete listWrap->widgetAt(0);
					}
					QDir dir(pluginsDir);
					const auto files = dir.entryInfoList(
						QStringList() << u"*.wgplugin"_q << u"*.json"_q,
						QDir::Files);
					if (files.isEmpty()) {
						listWrap->add(
							object_ptr<Ui::FlatLabel>(
								listWrap,
								rpl::single(QString("No plugins installed yet.\nDrop .wgplugin files into tdata/plugins or create a sample.")),
								st::boxLabel),
							st::boxRowPadding);
					}
					for (const auto &fi : files) {
						QFile f(fi.absoluteFilePath());
						QString name = fi.baseName();
						QString desc = u"WildGram Plugin"_q;
						bool enabled = true;
						if (f.open(QIODevice::ReadOnly)) {
							const auto doc = QJsonDocument::fromJson(f.readAll());
							if (doc.isObject()) {
								const auto obj = doc.object();
								if (obj.contains(u"name"_q)) {
									name = obj.value(u"name"_q).toString(name);
								}
								if (obj.contains(u"description"_q)) {
									desc = obj.value(u"description"_q).toString(desc);
								}
								enabled = obj.value(u"enabled"_q).toBool(true);
							}
							f.close();
						}
						const auto btn = listWrap->add(
							object_ptr<Ui::SettingsButton>(
								listWrap,
								rpl::single(name),
								st::settingsButton));
						btn->toggleOn(rpl::single(enabled));
						btn->toggledChanges(
						) | rpl::on_next([path = fi.absoluteFilePath()](bool on) {
							QFile file(path);
							if (file.open(QIODevice::ReadOnly)) {
								auto doc = QJsonDocument::fromJson(file.readAll());
								file.close();
								if (doc.isObject()) {
									auto obj = doc.object();
									obj[u"enabled"_q] = on;
									if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
										file.write(QJsonDocument(obj).toJson());
										file.close();
									}
								}
							}
						}, btn->lifetime());
					}
				};
				(*refresh)();

				Ui::AddSkip(container);
				Ui::AddDivider(container);
				Ui::AddSkip(container);

				container->add(
					object_ptr<Ui::SettingsButton>(
						container,
						rpl::single(QString("Install Plugin (.wgplugin / .json)")),
						st::settingsButton)
				)->addClickHandler([=] {
					const auto path = QFileDialog::getOpenFileName(
						box.get(),
						u"Install WildGram Plugin"_q,
						QString(),
						u"WildGram Plugins (*.wgplugin *.json)"_q);
					if (!path.isEmpty()) {
						const auto dest = pluginsDir + u"/"_q + QFileInfo(path).fileName();
						QFile::remove(dest);
						QFile::copy(path, dest);
						(*refresh)();
					}
				});

				container->add(
					object_ptr<Ui::SettingsButton>(
						container,
						rpl::single(QString("Create Sample Plugin")),
						st::settingsButton)
				)->addClickHandler([=] {
					const auto samplePath = pluginsDir + u"/sample.wgplugin"_q;
					QFile f(samplePath);
					if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
						QJsonObject obj;
						obj[u"name"_q] = u"Sample WildGram Plugin"_q;
						obj[u"version"_q] = u"1.0.0"_q;
						obj[u"description"_q] = u"Example plugin manifest"_q;
						obj[u"enabled"_q] = true;
						f.write(QJsonDocument(obj).toJson());
						f.close();
					}
					(*refresh)();
				});

				container->add(
					object_ptr<Ui::SettingsButton>(
						container,
						rpl::single(QString("Open Plugins Folder")),
						st::settingsButton)
				)->addClickHandler([=] {
					QDesktopServices::openUrl(QUrl::fromLocalFile(pluginsDir));
				});

				box->addButton(tr::lng_close(), [=] { box->closeBox(); });
			}));
		},
	});
}

void BuildLinks(SectionBuilder &builder) {
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	builder.addSubsectionTitle(tr::ayu_LinksHeader());

	const auto controller = builder.controller();

	builder.addButton({
		.id = u"ayu/channel"_q,
		.title = tr::ayu_LinksChannel(),
		.icon = { &st::menuIconChannel },
		.label = rpl::single(QString("@none")),
		.onClick = [=] {
		},
	});
	builder.addButton({
		.id = u"ayu/chat"_q,
		.title = tr::ayu_LinksChats(),
		.icon = { &st::menuIconChats },
		.label = rpl::single(QString("@none")),
		.onClick = [=] {
		},
	});
	builder.addButton({
		.id = u"ayu/crowdin"_q,
		.title = tr::ayu_LinksTranslate(),
		.icon = { &st::menuIconTranslate },
		.label = rpl::single(QString("@none")),
		.onClick = [=] {
		},
	});
	builder.addButton({
		.id = u"ayu/website"_q,
		.title = tr::ayu_LinksDocumentation(),
		.icon = { &st::menuIconIpAddress },
		.label = rpl::single(QString("@none")),
		.onClick = [=] {
		},
	});

	builder.addSkip();
}

const auto kMeta = BuildHelper({
	.id = AyuMain::Id(),
	.parentId = MainId(),
	.title = &tr::ayu_AyuPreferences,
	.icon = &st::menuIconPremium,
}, [](SectionBuilder &builder) {
	BuildLogo(builder);
	builder.addSkip();
	BuildVersionInfo(builder);
	BuildCategories(builder);
	BuildLinks(builder);
});

} // namespace

rpl::producer<QString> AyuMain::title() {
	return rpl::single(QString(""));
}

AyuMain::AyuMain(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuMain::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuMainId() {
	return AyuMain::Id();
}

} // namespace Settings
