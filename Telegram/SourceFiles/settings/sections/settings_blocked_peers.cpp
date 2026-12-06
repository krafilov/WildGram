/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "settings/sections/settings_blocked_peers.h"

#include "settings/settings_common_session.h"

#include "api/api_blocked_peers.h"
#include "apiwrap.h"
#include "data/data_changes.h"
#include "data/data_peer.h"
#include "lang/lang_keys.h"
#include "lottie/lottie_icon.h"
#include "main/main_session.h"
#include "settings/sections/settings_privacy_security.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "settings/settings_privacy_controllers.h"
#include "ui/widgets/buttons.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/boxes/confirm_box.h"
#include "ui/widgets/checkbox.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"
#include "window/window_session_controller.h"
#include "styles/style_settings.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"

namespace Settings {
namespace {

using namespace Builder;

void BuildBlockedSection(SectionBuilder &builder) {
	builder.add(nullptr, [] {
		return SearchEntry{
			.id = u"blocked/block-user"_q,
			.title = tr::lng_blocked_list_add(tr::now),
			.keywords = { u"block"_q, u"ban"_q, u"add"_q },
		};
	});
}

class Blocked : public Section<Blocked> {
public:
	Blocked(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	void showFinished() override;

	[[nodiscard]] rpl::producer<QString> title() override;

	[[nodiscard]] base::weak_qptr<Ui::RpWidget> createPinnedToTop(
		not_null<QWidget*> parent) override;

private:
	void setupContent();
	void checkTotal(int total);

	void visibleTopBottomUpdated(int visibleTop, int visibleBottom) override;

	const not_null<Ui::VerticalLayout*> _container;

	base::unique_qptr<Ui::RpWidget> _loading;

	rpl::variable<int> _countBlocked;

	rpl::event_stream<> _showFinished;
	rpl::event_stream<bool> _emptinessChanges;

	QPointer<Ui::RpWidget> _blockUserButton;

};

Blocked::Blocked(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller)
, _container(Ui::CreateChild<Ui::VerticalLayout>(this)) {

	setupContent();

	{
		auto padding = st::changePhoneIconPadding;
		padding.setBottom(padding.top());
		_loading = base::make_unique_q<Ui::PaddingWrap<>>(
			this,
			object_ptr<Ui::FlatLabel>(
				this,
				tr::lng_contacts_loading(),
				st::changePhoneDescription),
			std::move(padding));
		Ui::ResizeFitChild(
			this,
			_loading.get(),
			st::settingsBlockedHeightMin);
	}

	controller->session().api().blockedPeers().slice(
	) | rpl::on_next([=](const Api::BlockedPeers::Slice &slice) {
		_countBlocked = slice.total;
		checkTotal(slice.total);
	}, lifetime());

	controller->session().changes().peerUpdates(
		Data::PeerUpdate::Flag::IsBlocked
	) | rpl::on_next([=](const Data::PeerUpdate &update) {
		if (update.peer->isBlocked()) {
			checkTotal(1);
		}
	}, lifetime());
}

rpl::producer<QString> Blocked::title() {
	return tr::lng_settings_blocked_users();
}

base::weak_qptr<Ui::RpWidget> Blocked::createPinnedToTop(
		not_null<QWidget*> parent) {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(parent.get());

	Ui::AddSkip(content);

	const auto blockButton = AddButtonWithIcon(
		content,
		tr::lng_blocked_list_add(),
		st::settingsButtonActive,
		{ &st::menuIconBlockSettings });
	_blockUserButton = blockButton;
	blockButton->addClickHandler([=] {
		BlockedBoxController::BlockNewPeer(controller());
	});

	Ui::AddSkip(content);
	Ui::AddDividerText(content, tr::lng_blocked_list_about());

	{
		const auto subtitle = content->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				content,
				object_ptr<Ui::VerticalLayout>(content)))->setDuration(0);
		Ui::AddSkip(subtitle->entity());
		auto subtitleText = _countBlocked.value(
		) | rpl::map([=](int count) {
			return tr::lng_blocked_list_subtitle(tr::now, lt_count, count);
		});
		Ui::AddSubsectionTitle(
			subtitle->entity(),
			rpl::duplicate(subtitleText),
			st::settingsBlockedListSubtitleAddPadding);
		subtitle->toggleOn(
			rpl::merge(
				_emptinessChanges.events() | rpl::map(!rpl::mappers::_1),
				_countBlocked.value() | rpl::map(rpl::mappers::_1 > 0)
			) | rpl::distinct_until_changed());

		std::move(
			subtitleText
		) | rpl::on_next([=] {
			subtitle->entity()->resizeToWidth(content->width());
		}, subtitle->lifetime());
	}

	return base::make_weak(not_null<Ui::RpWidget*>{ content });
}

void Blocked::setupContent() {
	using namespace rpl::mappers;

	const auto listWrap = _container->add(
		object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			_container,
			object_ptr<Ui::VerticalLayout>(_container)));
	listWrap->toggleOn(
		_emptinessChanges.events_starting_with(true) | rpl::map(!_1),
		anim::type::instant);

	{
		const auto actions = listWrap->entity();
		const auto session = &this->controller()->session();
		const auto show = this->controller()->uiShow();
		const auto blockedPeers = actions->lifetime().make_state<std::vector<not_null<PeerData*>>>();
		session->api().blockedPeers().slice(
		) | rpl::on_next([=](const Api::BlockedPeers::Slice &slice) {
			blockedPeers->clear();
			blockedPeers->reserve(slice.list.size());
			for (const auto &item : slice.list) {
				blockedPeers->push_back(session->data().peer(item.id));
			}
		}, actions->lifetime());
		AddButtonWithIcon(
			actions,
			rpl::single(QString("Select Users to Unblock")),
			st::settingsButton,
			{ .icon = &st::menuIconSelect }
		)->addClickHandler([=] {
			if (blockedPeers->empty()) {
				return;
			}
			const auto snapshot = *blockedPeers;
			show->showBox(Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(rpl::single(QString("Select Users to Unblock")));
				const auto container = box->verticalLayout();
				auto checkboxes = std::make_shared<std::vector<std::pair<not_null<PeerData*>, QPointer<Ui::Checkbox>>>>();
				const auto selectedCount = std::make_shared<rpl::variable<int>>(0);

				const auto selectAll = container->add(
					object_ptr<Ui::Checkbox>(
						container,
						QString("Select All"),
						false),
					st::boxRowPadding);
				Ui::AddSkip(container);
				Ui::AddDivider(container);
				Ui::AddSkip(container);

				for (const auto peer : snapshot) {
					const auto cb = container->add(
						object_ptr<Ui::Checkbox>(container, peer->name(), false),
						st::boxRowPadding);
					checkboxes->emplace_back(peer, cb);
					cb->checkedChanges(
					) | rpl::on_next([=](bool) {
						auto count = 0;
						for (const auto &[p, boxPtr] : *checkboxes) {
							if (boxPtr && boxPtr->checked()) {
								++count;
							}
						}
						*selectedCount = count;
					}, cb->lifetime());
					Ui::AddSkip(container, st::defaultVerticalListSkip);
				}

				selectAll->checkedChanges(
				) | rpl::on_next([=](bool checked) {
					for (const auto &[p, boxPtr] : *checkboxes) {
						if (boxPtr) {
							boxPtr->setChecked(checked);
						}
					}
				}, selectAll->lifetime());

				box->addButton(
					selectedCount->value() | rpl::map([](int count) {
						return count > 0
							? QString("Unblock (%1)").arg(count)
							: QString("Unblock");
					}),
					[=] {
						for (const auto &[p, boxPtr] : *checkboxes) {
							if (boxPtr && boxPtr->checked()) {
								session->api().blockedPeers().unblock(p);
							}
						}
						box->closeBox();
					});
				box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
			}));
		});
		AddButtonWithIcon(
			actions,
			rpl::single(QString("Unblock All")),
			st::infoBlockButton,
			{ .icon = &st::menuIconDelete }
		)->addClickHandler([=] {
			if (blockedPeers->empty()) {
				return;
			}
			const auto snapshot = *blockedPeers;
			show->showBox(Ui::MakeConfirmBox({
				.text = QString("Unblock all %1 blocked users?").arg(snapshot.size()),
				.confirmed = [=](Fn<void()> close) {
					for (const auto peer : snapshot) {
						session->api().blockedPeers().unblock(peer);
					}
					close();
				},
			}));
		});
		Ui::AddDivider(actions);
	}

	{
		struct State {
			std::unique_ptr<BlockedBoxController> controller;
			std::unique_ptr<PeerListContentDelegateSimple> delegate;
		};

		auto controller = std::make_unique<BlockedBoxController>(
			this->controller());
		controller->setStyleOverrides(&st::settingsBlockedList);
		const auto content = listWrap->entity()->add(
			object_ptr<PeerListContent>(this, controller.get()));

		const auto state = content->lifetime().make_state<State>();
		state->controller = std::move(controller);
		state->delegate = std::make_unique<PeerListContentDelegateSimple>();

		state->delegate->setContent(content);
		state->controller->setDelegate(state->delegate.get());
	}

	const auto emptyWrap = _container->add(
		object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			_container,
			object_ptr<Ui::VerticalLayout>(_container)));
	emptyWrap->toggleOn(
		_emptinessChanges.events_starting_with(false),
		anim::type::instant);

	{
		const auto content = emptyWrap->entity();
		auto icon = CreateLottieIcon(
			content,
			{
				.name = u"blocked_peers_empty"_q,
				.sizeOverride = st::normalBoxLottieSize,
			},
			st::settingsBlockedListIconPadding);
		content->add(std::move(icon.widget));

		_showFinished.events(
		) | rpl::on_next([animate = std::move(icon.animate)] {
			animate(anim::repeat::once);
		}, content->lifetime());

		content->add(
			object_ptr<Ui::FlatLabel>(
				content,
				tr::lng_blocked_list_empty_title(),
				st::changePhoneTitle),
			st::changePhoneTitlePadding,
			style::al_top);

		content->add(
			object_ptr<Ui::FlatLabel>(
				content,
				tr::lng_blocked_list_empty_description(),
				st::changePhoneDescription),
			st::changePhoneDescriptionPadding,
			style::al_top);

		Ui::AddSkip(content, st::settingsBlockedListIconPadding.top());
	}

	widthValue(
	) | rpl::on_next([=](int width) {
		_container->resizeToWidth(width);
	}, _container->lifetime());

	rpl::combine(
		_container->heightValue(),
		_emptinessChanges.events_starting_with(true)
	) | rpl::on_next([=](int height, bool empty) {
		const auto subtitled = !empty || (_countBlocked.current() > 0);
		const auto total = st::settingsBlockedHeightMin;
		const auto padding = st::defaultSubsectionTitlePadding
			+ st::settingsBlockedListSubtitleAddPadding;
		const auto subtitle = st::defaultVerticalListSkip
			+ padding.top()
			+ st::defaultSubsectionTitle.style.font->height
			+ padding.bottom();
		const auto min = total - (subtitled ? subtitle : 0);
		resize(width(), std::max(height, min));
	}, _container->lifetime());

	const SectionBuildMethod buildMethod = [](
			not_null<Ui::VerticalLayout*> container,
			not_null<Window::SessionController*> controller,
			Fn<void(Type)> showOther,
			rpl::producer<> showFinished) {
		auto &lifetime = container->lifetime();
		const auto highlights = lifetime.make_state<HighlightRegistry>();

		auto builder = SectionBuilder(WidgetContext{
			.container = container,
			.controller = controller,
			.showOther = std::move(showOther),
			.isPaused = Window::PausedIn(
				controller,
				Window::GifPauseReason::Layer),
			.highlights = highlights,
		});

		BuildBlockedSection(builder);

		std::move(showFinished) | rpl::on_next([=] {
			for (const auto &[id, entry] : *highlights) {
				if (entry.widget) {
					controller->checkHighlightControl(
						id,
						entry.widget,
						base::duplicate(entry.args));
				}
			}
		}, lifetime);
	};

	build(_container, buildMethod);
}

void Blocked::checkTotal(int total) {
	_loading = nullptr;
	_emptinessChanges.fire(total <= 0);
}

void Blocked::visibleTopBottomUpdated(int visibleTop, int visibleBottom) {
	setChildVisibleTopBottom(_container, visibleTop, visibleBottom);
}

void Blocked::showFinished() {
	Section::showFinished();
	_showFinished.fire({});
	controller()->checkHighlightControl(
		u"blocked/block-user"_q,
		_blockUserButton);
}

const auto kMeta = BuildHelper({
	.id = Blocked::Id(),
	.parentId = PrivacySecurityId(),
	.title = &tr::lng_settings_blocked_users,
	.icon = &st::menuIconBlock,
}, [](SectionBuilder &builder) {
	BuildBlockedSection(builder);
});

} // namespace

Type BlockedPeersId() {
	return Blocked::Id();
}

} // namespace Settings
