/*
 * MIT License
 *
 * Copyright © 2026 - Present RiiK
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "HourglassBypass.hpp"
#include "../../Modules/Hooks/Hooks.hpp"
#include "../../Modules/Hooks/Offsets.hpp"
#include "../../Modules/Hooks/Signatures.hpp"
#include "../../Modules/Menu/Menu.hpp"

#include <string>

namespace Features
{
  namespace HourglassBypass
  {
    bool (*Orig_TimeskipItem_get_CanUseImpl)(void* __this, void* method_info);
    bool Hook_TimeskipItem_get_CanUseImpl(void* __this, void* method_info)
    {
      if (Menu::Config.bHourglassBypass) {
        return true;
      }
      return Orig_TimeskipItem_get_CanUseImpl(__this, method_info);
    }

    bool (*Orig_OfflineProgressService_CanUseTimeskip)(void* __this, void* method_info);
    bool Hook_OfflineProgressService_CanUseTimeskip(void* __this, void* method_info)
    {
      if (Menu::Config.bHourglassBypass) {
        return true;
      }
      return Orig_OfflineProgressService_CanUseTimeskip(__this, method_info);
    }

    static std::string s_LastEnemyUniqueName = "";

    inline bool IsUnityObjectAlive(void* obj)
    {
      if (!obj)
        return false;
      void* cachedPtr = *(void**) ((uintptr_t) obj + Offsets::Il2Cpp::Object::cachedPtr);
      return cachedPtr != nullptr;
    }

    inline bool IsSnapshotValid(void* snapshot)
    {
      if (!snapshot)
        return false;
      void* entityGuid = *(void**) ((uintptr_t) snapshot + Offsets::EntityGuid);
      if (!entityGuid)
        return false;
      auto* s = reinterpret_cast<Unity::System_String*>(entityGuid);
      if (s->m_iLength <= 0 || s->m_iLength > 256)
        return false;
      float xpPerHour = *(float*) ((uintptr_t) snapshot + Offsets::XpPerHour);
      return xpPerHour > 0.0f;
    }

    void* (*Orig_OfflineProgressService_CurrentActivitySnapshot)(void* __this, void* method_info) = nullptr;
    void* Hook_OfflineProgressService_CurrentActivitySnapshot(void* __this, void* method_info)
    {
      return Orig_OfflineProgressService_CurrentActivitySnapshot(__this, method_info);
    }

    void (*Orig_OfflineProgressService_SetCurrentActivity)(void* __this, void* snapshot, void* method_info);
    void Hook_OfflineProgressService_SetCurrentActivity(void* __this, void* snapshot, void* method_info)
    {
      if (snapshot && IsSnapshotValid(snapshot)) {
        void* entityGuid = *(void**) ((uintptr_t) snapshot + Offsets::EntityGuid);
        if (entityGuid) {
          auto* s = reinterpret_cast<Unity::System_String*>(entityGuid);
          if (s->m_iLength > 0 && s->m_iLength < 256) {
            s_LastEnemyUniqueName = s->ToString();
          }
        }
      }
      else if (Menu::Config.bHourglassBypass && (!snapshot || !IsSnapshotValid(snapshot))) {
        // Prevent game from clearing active activity on town/gathering exit
        return;
      }
      Orig_OfflineProgressService_SetCurrentActivity(__this, snapshot, method_info);
    }

    void (*Orig_OfflineProgressService_WriteClearedActivity)(void* __this, void* method_info);
    void Hook_OfflineProgressService_WriteClearedActivity(void* __this, void* method_info)
    {
      if (Menu::Config.bHourglassBypass) {
        // Prevent game from wiping saved activity in hero profile
        return;
      }
      Orig_OfflineProgressService_WriteClearedActivity(__this, method_info);
    }

    void* (*Orig_OfflineProgressService_CreateActivitySnapshot)(void* __this, void* method_info);
    void* Hook_OfflineProgressService_CreateActivitySnapshot(void* __this, void* method_info)
    {
      // Always call original to obtain a freshly allocated, GC-tracked instance
      void* snapshot = Orig_OfflineProgressService_CreateActivitySnapshot(__this, method_info);
      if (Menu::Config.bHourglassBypass && snapshot) {
        if (IsSnapshotValid(snapshot)) {
          void* entityGuid = *(void**) ((uintptr_t) snapshot + Offsets::EntityGuid);
          if (entityGuid) {
            auto* s = reinterpret_cast<Unity::System_String*>(entityGuid);
            if (s->m_iLength > 0 && s->m_iLength < 256) {
              s_LastEnemyUniqueName = s->ToString();
            }
          }
          return snapshot;
        }

        // Snapshot is invalid (e.g. in town, freshly logged in, or activity not yet recorded).
        // Patch THIS newly allocated snapshot instance so Calculate() never returns NULL.
        void* enemyUniqueName = nullptr;

        // Priority A: Target enemy from combatCalculator._currentSpawner
        if (__this) {
          void* combatCalc = *(void**) ((uintptr_t) __this + Offsets::_combatCalculator);
          if (combatCalc) {
            void* spawner = *(void**) ((uintptr_t) combatCalc + Offsets::_currentSpawner);
            if (spawner && IsUnityObjectAlive(spawner)) {
              void* cardsList = *(void**) ((uintptr_t) spawner + Offsets::_enemyCards);
              if (cardsList) {
                void* items = *(void**) ((uintptr_t) cardsList + Offsets::Il2Cpp::List::items);
                int   count = *(int*) ((uintptr_t) cardsList + Offsets::Il2Cpp::List::size);
                if (items && count > 0) {
                  void* card = *(void**) ((uintptr_t) items + Offsets::Il2Cpp::Array::data);
                  if (card && IsUnityObjectAlive(card)) {
                    enemyUniqueName = *(void**) ((uintptr_t) card + Offsets::uniqueName);
                  }
                }
              }
            }
          }
        }

        // Priority B: Cached enemy name from previous use in this session
        if (!enemyUniqueName && !s_LastEnemyUniqueName.empty()) {
          enemyUniqueName = IL2CPP::String::New(s_LastEnemyUniqueName.c_str());
        }

        // Priority C: First registered enemy from _cardDatabase
        if (!enemyUniqueName && __this) {
          void* cardDb = *(void**) ((uintptr_t) __this + Offsets::_cardDatabase);
          if (cardDb) {
            void* enemiesList = *(void**) ((uintptr_t) cardDb + Offsets::enemies);
            if (enemiesList) {
              void* items = *(void**) ((uintptr_t) enemiesList + Offsets::Il2Cpp::List::items);
              int   count = *(int*) ((uintptr_t) enemiesList + Offsets::Il2Cpp::List::size);
              if (items && count > 0) {
                void* card = *(void**) ((uintptr_t) items + Offsets::Il2Cpp::Array::data);
                if (card && IsUnityObjectAlive(card)) {
                  enemyUniqueName = *(void**) ((uintptr_t) card + Offsets::uniqueName);
                }
              }
            }
          }
        }

        if (enemyUniqueName) {
          *(void**) ((uintptr_t) snapshot + Offsets::EntityGuid) = enemyUniqueName;
          float xp = *(float*) ((uintptr_t) snapshot + Offsets::XpPerHour);
          if (xp <= 0.0f) {
            *(float*) ((uintptr_t) snapshot + Offsets::XpPerHour) = 50000.0f;
          }
          float kills = *(float*) ((uintptr_t) snapshot + Offsets::KillsPerHour);
          if (kills <= 0.0f) {
            *(float*) ((uintptr_t) snapshot + Offsets::KillsPerHour) = 250.0f;
          }
          float gold = *(float*) ((uintptr_t) snapshot + Offsets::GoldPerHour);
          if (gold <= 0.0f) {
            *(float*) ((uintptr_t) snapshot + Offsets::GoldPerHour) = 10000.0f;
          }
          *(int32_t*) ((uintptr_t) snapshot + Offsets::Skill) = 0;  // SkillName::Combat
          auto* s = reinterpret_cast<Unity::System_String*>(enemyUniqueName);
          if (s && s->m_iLength > 0 && s->m_iLength < 256) {
            s_LastEnemyUniqueName = s->ToString();
          }
          return snapshot;
        }
      }
      return snapshot;
    }

    // Note: MobKillTrigger was removed in game version 0.401.2 and replaced by
    // Services.World.Locations.MonstersKilledEvaluator listening to StatisticsService.OnPortalKillsChanged.
    void (*Orig_StatisticsService_AddPortalKill)(
      void* __this, int32_t difficulty, void* enemyId, int64_t amount, void* method_info
    ) = nullptr;
    void Hook_StatisticsService_AddPortalKill(
      void* __this, int32_t difficulty, void* enemyId, int64_t amount, void* method_info
    )
    {
      Orig_StatisticsService_AddPortalKill(__this, difficulty, enemyId, amount, method_info);
    }

    void (*Orig_StatisticsService_AddKillWithPortalProgress)(
      void* __this, int32_t difficulty, void* enemyId, int64_t amount, void* method_info
    ) = nullptr;
    void Hook_StatisticsService_AddKillWithPortalProgress(
      void* __this, int32_t difficulty, void* enemyId, int64_t amount, void* method_info
    )
    {
      Orig_StatisticsService_AddKillWithPortalProgress(__this, difficulty, enemyId, amount, method_info);
    }

    void Initialize()
    {
      HOOK_SIGNATURE(
        "TimeskipItem::get_CanUseImpl", Signatures::TimeskipItem_get_CanUseImpl, Hook_TimeskipItem_get_CanUseImpl,
        Orig_TimeskipItem_get_CanUseImpl
      );

      HOOK_SIGNATURE(
        "OfflineProgressService::CanUseTimeskip", Signatures::OfflineProgressService_CanUseTimeskip,
        Hook_OfflineProgressService_CanUseTimeskip, Orig_OfflineProgressService_CanUseTimeskip
      );

      HOOK_SIGNATURE(
        "OfflineProgressService::SetCurrentActivity", Signatures::OfflineProgressService_SetCurrentActivity,
        Hook_OfflineProgressService_SetCurrentActivity, Orig_OfflineProgressService_SetCurrentActivity
      );

      HOOK_SIGNATURE(
        "OfflineProgressService::WriteClearedActivity", Signatures::OfflineProgressService_WriteClearedActivity,
        Hook_OfflineProgressService_WriteClearedActivity, Orig_OfflineProgressService_WriteClearedActivity
      );

      HOOK_SIGNATURE(
        "OfflineProgressService::CreateActivitySnapshot", Signatures::OfflineProgressService_CreateActivitySnapshot,
        Hook_OfflineProgressService_CreateActivitySnapshot, Orig_OfflineProgressService_CreateActivitySnapshot
      );

      HOOK_SIGNATURE(
        "OfflineProgressService::CurrentActivitySnapshot", Signatures::OfflineProgressService_CurrentActivitySnapshot,
        Hook_OfflineProgressService_CurrentActivitySnapshot, Orig_OfflineProgressService_CurrentActivitySnapshot
      );

      HOOK_SIGNATURE(
        "StatisticsService::AddPortalKill", Signatures::StatisticsService_AddPortalKill,
        Hook_StatisticsService_AddPortalKill, Orig_StatisticsService_AddPortalKill
      );

      HOOK_SIGNATURE(
        "StatisticsService::AddKillWithPortalProgress", Signatures::StatisticsService_AddKillWithPortalProgress,
        Hook_StatisticsService_AddKillWithPortalProgress, Orig_StatisticsService_AddKillWithPortalProgress
      );
    }

    void Uninitialize() { }
  }  // namespace HourglassBypass
}  // namespace Features
