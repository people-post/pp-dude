#pragma once

#include "core/crypto/CryptoTypes.h"
#include "core/crypto/IDekConsumer.h"
#include "config/ConfigSecrets.h"

#include <functional>
#include <mutex>
#include <string>
#include "config/types/Names.h"

namespace pp::dude::config {

/**
 * `{profile}/secrets.enc`: the typed model API key under the profile DEK (FileCipher, AAD purpose
 * "config-secrets"), schema_version 1 (PB-034). A DEK consumer like IdentityStore: Ready() once the
 * vault is unlocked. The file is removed when there is nothing to keep.
 */
class ConfigSecretsStore : public IDekConsumer, public IConfigSecrets {
public:
  explicit ConfigSecretsStore(const ProfileSecretsEngine& engine);
  ~ConfigSecretsStore() override;

  using PostTask = std::function<void(std::function<void()>)>;

  /**
   * `callback` runs once the DEK has arrived (SessionStore::ApplyConfigSecrets hangs here), handed to `post`: never
   * inside SetDek, where the engine's lock is held and a call back into the engine fails (pp-cpp-core v7.17).
   */
  void SetOnReady(std::function<void()> callback, PostTask post);

  Roe<void> SetDek(ByteVector dek) override;
  void ClearDek() override;

  bool Ready() const override;
  Roe<ConfigSecrets> Load() const override;
  Roe<void> Store(const ConfigSecrets& secrets) override;

  static std::string PathFor(const std::string& profile_data_dir);
  /** Pure codec, for tests and Load/Store. */
  static Roe<ByteVector> Seal(const ByteVector& dek, const std::string& profile_id, const ConfigSecrets& secrets);
  static Roe<ConfigSecrets> Open(const ByteVector& dek, const std::string& profile_id, const ByteVector& blob);

private:
  const ProfileSecretsEngine& engine_;
  std::function<void()> on_ready_;
  PostTask post_;
  mutable std::mutex mutex_;
  ByteVector dek_;
};

} // namespace pp::dude::config
