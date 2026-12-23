/*
* Part of the Oxygen Engine / Sonic 3 A.I.R. software distribution.
* Copyright (C) 2017-2026 by Eukaryot
*
* Published under the GNU GPLv3 open source software license, see license.txt
* or https://www.gnu.org/licenses/gpl-3.0.en.html
*/

#include "sonic3air/pch.h"
#include "sonic3air/scriptimpl/ModLevelEditor.h"

#include "oxygen/application/Application.h"
#include "oxygen/simulation/EmulatorInterface.h"
#include "oxygen/simulation/Simulation.h"
#include "oxygen/menu/imgui/ImGuiManager.h"

#if defined(SUPPORT_IMGUI)

namespace
{
	class ModLevelEditorWindow : public ImGuiContentProvider
	{
	public:
		static const uint64 PROVIDER_KEY = rmx::constMurmur2_64("S3AIRModLevelEditor");

		void buildImGuiContent() override
		{
			ImGui::SetNextWindowSize(ImVec2(420.0f, 360.0f), ImGuiCond_FirstUseEver);
			if (!ImGui::Begin("S3AIR Level Editor", &mOpen))
			{
				ImGui::End();
				if (!mOpen)
					mRemoveContentProvider = true;
				return;
			}

			if (!mOpen)
			{
				mRemoveContentProvider = true;
				ImGui::End();
				return;
			}

			EmulatorInterface& emulator = Application::instance().getSimulation().getEmulatorInterface();
			if (!emulator.isValidMemoryRegion(0xffff8000, 8))
			{
				ImGui::TextUnformatted("Level memory is not available.");
				ImGui::End();
				return;
			}

			const int foregroundWidth = emulator.readMemory16(0xffff8000);
			const int backgroundWidth = emulator.readMemory16(0xffff8002);
			const int foregroundHeight = emulator.readMemory16(0xffff8004);
			const int backgroundHeight = emulator.readMemory16(0xffff8006);

			ImGui::Text("Foreground: %d x %d chunks", foregroundWidth, foregroundHeight);
			ImGui::Text("Background: %d x %d chunks", backgroundWidth, backgroundHeight);
			ImGui::TextUnformatted("Each chunk covers 128 x 128 pixels.");
			ImGui::Separator();

			ImGui::Combo("Layer", &mLayer, "Foreground\0Background\0");
			const int selectedWidth = (mLayer == 0) ? foregroundWidth : backgroundWidth;
			const int selectedHeight = (mLayer == 0) ? foregroundHeight : backgroundHeight;
			if (selectedWidth <= 0 || selectedHeight <= 0 || selectedWidth > 512 || selectedHeight > 512)
			{
				ImGui::TextUnformatted("No editable level layout is loaded.");
				ImGui::End();
				return;
			}

			mChunkX = std::max(0, std::min(mChunkX, selectedWidth - 1));
			mChunkY = std::max(0, std::min(mChunkY, selectedHeight - 1));
			ImGui::InputInt("Chunk X", &mChunkX);
			ImGui::InputInt("Chunk Y", &mChunkY);
			mChunkX = std::max(0, std::min(mChunkX, selectedWidth - 1));
			mChunkY = std::max(0, std::min(mChunkY, selectedHeight - 1));

			const uint32 pointerEntryAddress = 0xffff8008u + (uint32)mChunkY * 4u + (uint32)mLayer * 2u;
			if (!emulator.isValidMemoryRegion(pointerEntryAddress, 2))
			{
				ImGui::TextUnformatted("Chunk row pointer is not available.");
				ImGui::End();
				return;
			}

			const uint16 rowPointer = emulator.readMemory16(pointerEntryAddress);
			const uint32 rowAddress = 0xffff0000u | rowPointer;
			const uint32 rowBytes = (uint32)selectedWidth * 2u;
			if (rowPointer == 0 || !emulator.isValidMemoryRegion(rowAddress, rowBytes))
			{
				ImGui::TextUnformatted("Chunk row is outside valid RAM.");
				ImGui::End();
				return;
			}

			const uint32 cellAddress = rowAddress + (uint32)mChunkX * 2u;
			if (!emulator.isValidMemoryRegion(cellAddress, 2))
			{
				ImGui::TextUnformatted("Selected chunk is not available.");
				ImGui::End();
				return;
			}

			const uint16 currentValue = emulator.readMemory16(cellAddress);
			if (!mHasSelectedCell || mSelectedCellAddress != cellAddress)
			{
				mSelectedCellAddress = cellAddress;
				mChunkValue = currentValue;
				mValueDirty = false;
				mHasSelectedCell = true;
			}
			if (!mValueDirty)
				mChunkValue = currentValue;

			ImGui::Separator();
			ImGui::Text("Selected chunk: (%d, %d)", mChunkX, mChunkY);
			ImGui::Text("RAM address: 0x%08X", cellAddress);
			ImGui::Text("Current ID: 0x%04X", currentValue);
			if (ImGui::InputInt("New chunk ID", &mChunkValue))
			{
				mChunkValue = std::max(0, std::min(mChunkValue, 0xffff));
				mValueDirty = true;
			}
			if (ImGui::Button("Apply"))
			{
				mUndoAddress = cellAddress;
				mUndoValue = currentValue;
				mHasUndo = true;
				emulator.writeMemory16(cellAddress, (uint16)mChunkValue);
				mValueDirty = false;
			}
			ImGui::SameLine();
			if (ImGui::Button("Undo last write") && mHasUndo && emulator.isValidMemoryRegion(mUndoAddress, 2))
			{
				emulator.writeMemory16(mUndoAddress, mUndoValue);
				mHasUndo = false;
				if (mUndoAddress == cellAddress)
				{
					mChunkValue = mUndoValue;
					mValueDirty = false;
				}
			}
			ImGui::TextWrapped("Edits affect the current level RAM only. They are not exported to a mod file yet.");
			ImGui::End();
		}

	private:
		bool mOpen = true;
		int mLayer = 0;
		int mChunkX = 0;
		int mChunkY = 0;
		int mChunkValue = 0;
		bool mValueDirty = false;
		bool mHasSelectedCell = false;
		uint32 mSelectedCellAddress = 0;
		bool mHasUndo = false;
		uint32 mUndoAddress = 0;
		uint16 mUndoValue = 0;
	};
}

#endif


bool ModLevelEditor::open()
{
#if defined(SUPPORT_IMGUI)
	ImGuiManager::instance().getOrAddImGuiContentProvider<ModLevelEditorWindow>(100);
	return true;
#else
	return false;
#endif
}
