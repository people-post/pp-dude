#include "view/account/AccountModel.h"

#include "view/DataEvent.h"
#include "view/ViewCatalog.h"
#include "view/shell/DataModelHost.h"

#include <ui/data/DataModelHandle.h>

#include <utility>

namespace pp::dude::view {

AccountModel::AccountModel(AccountActions actions) : actions_(std::move(actions)) {}

void AccountModel::BindMount(std::function<void(const std::string& body)> mount_sheet) {
  mount_sheet_ = std::move(mount_sheet);
}

bool AccountModel::RegisterModel(ui::Context* context) {
  if (!context) {
    return false;
  }
  return DataModelHost::Instance().Register(context, "account", [this](ui::DataModelConstructor& ctor) {
    ctor.Bind("view", &page_view_);
    ctor.Bind("busy", &busy_);
    ctor.Bind("sheet_open", &sheet_shown_); // the in-page card shows "Getting ready…" only when no sheet is up
    const auto call = [](const std::function<void()>& action) {
      return DataEvent<>([&action]() {
        if (action) {
          action();
        }
      });
    };
    ctor.BindEventCallback("account_new", call(actions_.new_account));
    ctor.BindEventCallback("account_have", call(actions_.have_account));
    ctor.BindEventCallback("account_retry", call(actions_.retry));
    ctor.BindEventCallback("account_close", call(actions_.close));
  });
}

void AccountModel::SetPageView(const std::string& key) {
  if (page_view_ == key) {
    return;
  }
  page_view_ = key;
  DataModelHost::Instance().Dirty("account", "view");
}

void AccountModel::SetBusy(const bool busy) {
  busy_ = busy;
  DataModelHost::Instance().Dirty("account", "busy");
}

void AccountModel::ShowSheet(const bool shown) {
  if (sheet_shown_ == shown) {
    return;
  }
  sheet_shown_ = shown;
  DataModelHost::Instance().Dirty("account", "sheet_open");
  if (mount_sheet_) {
    mount_sheet_(shown ? ViewCatalog::LoadBody("account_sheet") : std::string());
  }
}

} // namespace pp::dude::view
